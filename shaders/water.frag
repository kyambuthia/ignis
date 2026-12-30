#version 450

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D uField;

layout(push_constant) uniform PushData {
    vec2  resolution;
    vec2  boatPos;
    vec2  boatDir;
    vec2  buoyPos;
    vec2  cursorPos;
    float time;
    float boatSpeed;
    float brushRadius;
    float cursorMode;
} pc;

// Simple hash/value noise for caustics and sand grain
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
    vec2 p = uv * 26.0;
    float n1 = noise(p + vec2(t * 0.7, -t * 0.5));
    float n2 = noise(p * 1.4 - vec2(t * 0.4, t * 0.6));
    float c = abs(n1 - n2);
    return pow(clamp(1.0 - c * 3.2, 0.0, 1.0), 3.0);
}

float sdBox(vec2 p, vec2 b) {
    vec2 d = abs(p) - b;
    return length(max(d, 0.0)) + min(max(d.x, d.y), 0.0);
}

float sdBoat(vec2 p) {
    // Boat pointing along +X in local space
    float hull = sdBox(p - vec2(-0.002, 0.0), vec2(0.016, 0.0085));
    // Tapered bow
    float bow = length(p - vec2(0.014, 0.0)) - 0.0085;
    // Combine and round
    float d = min(hull, bow);
    // Pointy tip
    vec2 q = p - vec2(0.022, 0.0);
    float tip = max(q.x * 0.8 + abs(q.y) * 1.2 - 0.007, -p.x - 0.018);
    return min(d, tip) - 0.0015;
}

void main()
{
    vec2 texel = 1.0 / vec2(textureSize(uField, 0));
    vec4 center = texture(uField, vUV);

    float surfH   = center.r;
    float terrain = center.g;
    float foam    = center.b;
    float depth   = center.a;

    // Terrain normal for island lighting
    float tL = texture(uField, vUV - vec2(texel.x, 0.0)).g;
    float tR = texture(uField, vUV + vec2(texel.x, 0.0)).g;
    float tD = texture(uField, vUV - vec2(0.0, texel.y)).g;
    float tU = texture(uField, vUV + vec2(0.0, texel.y)).g;
    vec3 tNormal = normalize(vec3((tL - tR) * 18.0, (tD - tU) * 18.0, 1.0));

    vec3 sunDir = normalize(vec3(0.55, -0.65, 0.72));
    float tDiff = max(dot(tNormal, sunDir), 0.0);

    // Terrain color palette (seabed -> wet sand -> dry sand -> grass -> rock)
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

    // Water shading where depth > 0
    if (depth > 0.0015) {
        float hL = texture(uField, vUV - vec2(texel.x, 0.0)).r;
        float hR = texture(uField, vUV + vec2(texel.x, 0.0)).r;
        float hD = texture(uField, vUV - vec2(0.0, texel.y)).r;
        float hU = texture(uField, vUV + vec2(0.0, texel.y)).r;

        vec3 wNormal = normalize(vec3((hL - hR) * 32.0, (hD - hU) * 32.0, 1.0));
        vec3 viewDir = vec3(0.0, 0.0, 1.0);

        float fresnel = pow(1.0 - max(dot(wNormal, viewDir), 0.0), 3.5);
        fresnel = clamp(0.06 + fresnel * 0.78, 0.0, 0.9);

        // Shallow turquoise to deep sapphire
        float depthFactor = clamp(depth * 3.8, 0.0, 1.0);
        vec3 shallowCol = vec3(0.06, 0.64, 0.70);
        vec3 deepCol    = vec3(0.02, 0.16, 0.36);
        vec3 waterBody  = mix(shallowCol, deepCol, depthFactor);

        // Underwater caustics in shallows
        float caustics = causticPattern(vUV + wNormal.xy * 0.03, pc.time);
        waterBody += vec3(0.18, 0.30, 0.32) * caustics * (1.0 - depthFactor * 0.85);

        // Refracted seabed tint in very shallow water
        float refractMix = smoothstep(0.0, 0.09, depth);
        vec3 refracted = mix(landCol * 0.88, waterBody, refractMix);

        // Sky reflection + sun specular
        vec3 skyCol = vec3(0.55, 0.80, 0.96);
        vec3 halfVec = normalize(sunDir + viewDir);
        float spec = pow(max(dot(wNormal, halfVec), 0.0), 96.0);

        vec3 waterCol = mix(refracted, skyCol, fresnel);
        waterCol += vec3(1.0, 0.97, 0.86) * spec * 1.1;

        // Shoreline & wave-crest foam
        float shoreFoam = (1.0 - smoothstep(0.002, 0.022, depth)) * 0.55;
        float totalFoam = clamp(foam + shoreFoam, 0.0, 1.0);
        waterCol = mix(waterCol, vec3(0.94, 0.98, 1.0), totalFoam * 0.85);

        float waterAlpha = smoothstep(0.0015, 0.007, depth);
        finalCol = mix(landCol, waterCol, waterAlpha);
    }

    // Aspect-corrected coordinates for crisp SDF objects (boat, buoy, cursor)
    float aspect = pc.resolution.x / max(pc.resolution.y, 1.0);
    vec2 uvAspect = vec2(vUV.x * aspect, vUV.y);

    // --- Collectible Buoy ---
    vec2 buoyDelta = uvAspect - vec2(pc.buoyPos.x * aspect, pc.buoyPos.y);
    float buoyDist = length(buoyDelta);
    float pulse = 0.003 * sin(pc.time * 4.5);
    float buoyRing = abs(buoyDist - (0.016 + pulse)) - 0.0025;
    float buoyCore = buoyDist - 0.008;
    // Soft glow
    finalCol += vec3(1.0, 0.72, 0.18) * exp(-buoyDist * 45.0) * 0.45;
    if (buoyRing < 0.0015) {
        float a = 1.0 - smoothstep(-0.001, 0.0015, buoyRing);
        finalCol = mix(finalCol, vec3(1.0, 0.85, 0.25), a);
    }
    if (buoyCore < 0.0015) {
        float a = 1.0 - smoothstep(-0.001, 0.0015, buoyCore);
        finalCol = mix(finalCol, vec3(1.0, 0.36, 0.12), a);
    }

    // --- Playable Boat ---
    vec2 bPos = vec2(pc.boatPos.x * aspect, pc.boatPos.y);
    vec2 rel = uvAspect - bPos;
    vec2 fwd = normalize(pc.boatDir);
    vec2 right = vec2(-fwd.y, fwd.x);
    vec2 localBoat = vec2(dot(rel, fwd), dot(rel, right));

    // Drop shadow
    vec2 shadowLocal = localBoat - vec2(-0.004, 0.004);
    float shadowD = sdBoat(shadowLocal);
    float shadowAlpha = (1.0 - smoothstep(-0.002, 0.006, shadowD)) * 0.35;
    finalCol *= (1.0 - shadowAlpha);

    float boatD = sdBoat(localBoat);
    if (boatD < 0.002) {
        float a = 1.0 - smoothstep(-0.001, 0.0015, boatD);
        // Hull wood + white cabin + orange bow stripe
        vec3 hullCol = vec3(0.88, 0.90, 0.92);
        if (localBoat.x > 0.008) hullCol = vec3(0.95, 0.42, 0.14);
        if (abs(localBoat.y) < 0.0045 && localBoat.x > -0.010 && localBoat.x < 0.005) {
            hullCol = vec3(0.18, 0.24, 0.32); // cockpit
        }
        // Dark outline
        if (boatD > -0.0018) hullCol = vec3(0.10, 0.12, 0.16);
        finalCol = mix(finalCol, hullCol, a);
    }

    // --- Cursor Brush Ring ---
    if (pc.cursorPos.x >= 0.0 && pc.cursorPos.y >= 0.0) {
        vec2 cDelta = uvAspect - vec2(pc.cursorPos.x * aspect, pc.cursorPos.y);
        float cDist = length(cDelta);
        float ring = abs(cDist - pc.brushRadius) - 0.0012;
        if (ring < 0.0015) {
            vec3 ringCol = vec3(0.85, 0.95, 1.0);
            if (pc.cursorMode > 0.5 && pc.cursorMode < 1.5) ringCol = vec3(0.95, 0.80, 0.45);
            if (pc.cursorMode > 1.5) ringCol = vec3(0.95, 0.40, 0.35);
            float a = (1.0 - smoothstep(-0.001, 0.0015, ring)) * 0.65;
            finalCol = mix(finalCol, ringCol, a);
        }
    }

    outColor = vec4(finalCol, 1.0);
}
