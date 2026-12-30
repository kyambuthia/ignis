#version 450

layout(location = 0) in vec2 vNDC;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform SkyPush {
    mat4 invViewProj;
} pc;

void main()
{
    vec4 farWorld = pc.invViewProj * vec4(vNDC, 1.0, 1.0);
    vec4 nearWorld = pc.invViewProj * vec4(vNDC, 0.0, 1.0);
    vec3 dir = normalize(farWorld.xyz / farWorld.w - nearWorld.xyz / nearWorld.w);

    float h = clamp(dir.y, -0.2, 1.0);
    vec3 horizon = vec3(0.68, 0.85, 0.96);
    vec3 zenith  = vec3(0.16, 0.42, 0.78);
    vec3 col = mix(horizon, zenith, pow(max(h, 0.0), 0.55));

    // Sun disc + warm atmospheric halo
    vec3 sunDir = normalize(vec3(0.55, 0.85, -0.45));
    float sunDot = max(dot(dir, sunDir), 0.0);
    col += vec3(1.0, 0.90, 0.70) * pow(sunDot, 16.0) * 0.25;
    col += vec3(1.0, 0.97, 0.88) * smoothstep(0.997, 0.9992, sunDot) * 1.4;

    outColor = vec4(col, 1.0);
}
