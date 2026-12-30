#version 450

layout(location = 0) in vec2 vUV;
layout(location = 1) in vec3 vWorldPos;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D uField;

layout(push_constant) uniform WaterPush {
    mat4  viewProj;
    vec4  cursorInfo;   // xy = cursorUV, z = brushRadius, w = cursorMode
    vec4  params;       // x = time, y = gridW, z = gridH, w = heightScale
} pc;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash21(i + vec2(0.0, 0.0)), hash21(i + vec2(1.0, 0.0)), u.x),
        mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), u.x),
        u.y
    );
}

float causticPattern(vec2 uv, float t) {
    vec2 p = uv * 28.0;
    float n1 = noise(p + vec2(t * 0.7, -t * 0.5));
    float n2 = noise(p * 1.4 - vec2(t * 0.4, t * 0.6));
    float c = abs(n1 - n2);
    return pow(clamp(1.0 - c * 3.2, 0.0, 1.0), 3.0);
}

void main()
{
    vec2 texel = 1.0 / vec2(textureSize(uField, 0));
    vec4 center = texture(uField, vUV);

    float terrain = center.g;
    float foam    = center.b;
    float depth   = center.a;

    // Terrain normal (world Y-up)
    float tL = texture(uField, vUV - vec2(texel.x, 0.0)).g;
    float tR = texture(uField, vUV + vec2(texel.x, 0.0)).g;
    float tD = texture(uField, vUV - vec2(0.0, texel.y)).g;
    float tU = texture(uField, vUV + vec2(0.0, texel.y)).g;
    vec3 tNormal = normalize(vec3((tL - tR) * 18.0, 1.0, (tD - tU) * 18.0));

    vec3 sunDir = normalize(vec3(0.55, 0.85, -0.45));
    float tDiff = max(dot(tNormal, sunDir), 0.0);

    float grain = (noise(vUV * 160.0) - 0.5) * 0.04;
    vec3 seabedCol = vec3(0.56, 0.50, 0.36) + grain;
    vec3 sandCol   = vec3(0.86, 0.78, 0.58) + grain;
    vec3 grassCol  = vec3(0.24, 0.52, 0.22) + grain * 1.2;
    vec3 rockCol   = vec3(0.42, 0.41, 0.40) + grain;

    vec3 landCol = mix(seabedCol, sandCol, smoothstep(0.38, 0.46, terrain));
    landCol = mix(landCol, grassCol, smoothstep(0.49, 0.57, terrain));
    landCol = mix(landCol, rockCol, smoothstep(0.68, 0.80, terrain));
    landCol *= (0.45 + 0.65 * tDiff);

    vec3 finalCol = landCol;

    if (depth > 0.0015) {
        float hL = texture(uField, vUV - vec2(texel.x, 0.0)).r;
        float hR = texture(uField, vUV + vec2(texel.x, 0.0)).r;
        float hD = texture(uField, vUV - vec2(0.0, texel.y)).r;
        float hU = texture(uField, vUV + vec2(0.0, texel.y)).r;

        vec3 wNormal = normalize(vec3((hL - hR) * 28.0, 1.0, (hD - hU) * 28.0));
        vec3 viewDir = normalize(vec3(0.0, 1.0, 0.55));

        float fresnel = pow(1.0 - max(dot(wNormal, viewDir), 0.0), 3.2);
        fresnel = clamp(0.08 + fresnel * 0.76, 0.0, 0.9);

        float depthFactor = clamp(depth * 3.8, 0.0, 1.0);
        vec3 shallowCol = vec3(0.06, 0.64, 0.70);
        vec3 deepCol    = vec3(0.02, 0.16, 0.36);
        vec3 waterBody  = mix(shallowCol, deepCol, depthFactor);

        float caustics = causticPattern(vUV + wNormal.xz * 0.03, pc.params.x);
        waterBody += vec3(0.18, 0.30, 0.32) * caustics * (1.0 - depthFactor * 0.85);

        float refractMix = smoothstep(0.0, 0.09, depth);
        vec3 refracted = mix(landCol * 0.88, waterBody, refractMix);

        vec3 skyCol = vec3(0.55, 0.80, 0.96);
        vec3 halfVec = normalize(sunDir + viewDir);
        float spec = pow(max(dot(wNormal, halfVec), 0.0), 96.0);

        vec3 waterCol = mix(refracted, skyCol, fresnel);
        waterCol += vec3(1.0, 0.97, 0.86) * spec * 1.1;

        float shoreFoam = (1.0 - smoothstep(0.002, 0.022, depth)) * 0.55;
        float totalFoam = clamp(foam + shoreFoam, 0.0, 1.0);
        waterCol = mix(waterCol, vec3(0.94, 0.98, 1.0), totalFoam * 0.85);

        float waterAlpha = smoothstep(0.0015, 0.007, depth);
        finalCol = mix(landCol, waterCol, waterAlpha);
    }

    // Cursor brush ring projected onto world XZ
    if (pc.cursorInfo.x >= 0.0 && pc.cursorInfo.y >= 0.0) {
        vec2 delta = (vUV - pc.cursorInfo.xy) * vec2(1.3333333, 1.0);
        float cDist = length(delta);
        float ring = abs(cDist - pc.cursorInfo.z) - 0.0022;
        if (ring < 0.002) {
            vec3 ringCol = vec3(0.85, 0.95, 1.0);
            if (pc.cursorInfo.w > 0.5 && pc.cursorInfo.w < 1.5) ringCol = vec3(0.95, 0.80, 0.45);
            if (pc.cursorInfo.w > 1.5) ringCol = vec3(0.95, 0.40, 0.35);
            float a = (1.0 - smoothstep(-0.0015, 0.002, ring)) * 0.72;
            finalCol = mix(finalCol, ringCol, a);
        }
    }

    outColor = vec4(finalCol, 1.0);
}
