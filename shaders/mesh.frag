#version 450

layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec3 vColor;
layout(location = 2) in vec2 vUV;

layout(set = 0, binding = 0) uniform sampler2D uBannerTex;

layout(location = 0) out vec4 outColor;

void main()
{
    vec3 N = normalize(vNormal);
    vec3 sunDir = normalize(vec3(0.55, 0.85, -0.45));
    vec3 viewDir = normalize(vec3(0.0, 0.8, 0.6));

    float diff = max(dot(N, sunDir), 0.0);
    float sky  = 0.5 + 0.5 * N.y;
    vec3 ambient = mix(vec3(0.18, 0.24, 0.30), vec3(0.45, 0.55, 0.65), sky);

    if (vUV.x >= 0.0) {
        // F1 sponsor banner: floodlit & high-contrast so text stays readable from any angle
        vec3 texCol = texture(uBannerTex, vUV).rgb;
        float panelLit = 0.78 + 0.22 * diff;
        outColor = vec4(texCol * panelLit, 1.0);
        return;
    }

    vec3 halfVec = normalize(sunDir + viewDir);
    float spec = pow(max(dot(N, halfVec), 0.0), 48.0) * 0.45;

    float isBeacon = smoothstep(2.4, 2.75, vColor.r + vColor.g + vColor.b);
    vec3 lit = vColor * (ambient * 0.55 + diff * 0.85) + vec3(spec);
    lit += vColor * isBeacon * 0.45;

    outColor = vec4(lit, 1.0);
}
