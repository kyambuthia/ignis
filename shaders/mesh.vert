#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inColor;

layout(push_constant) uniform MeshPush {
    mat4 viewProj;
    mat4 model;
} pc;

layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec3 vColor;
layout(location = 2) out vec3 vWorldPos;

void main()
{
    vec4 world = pc.model * vec4(inPos, 1.0);
    vWorldPos = world.xyz;
    vNormal = mat3(pc.model) * inNormal;
    vColor = inColor;
    gl_Position = pc.viewProj * world;
}
