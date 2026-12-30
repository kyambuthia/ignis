#version 450

layout(location = 0) in vec3  inWorldPos;
layout(location = 1) in float inSize;
layout(location = 2) in float inAlpha;

layout(push_constant) uniform ParticlePush {
    mat4 viewProj;
    vec4 camRight;
    vec4 camUp;
} pc;

layout(location = 0) out vec2  vLocal;
layout(location = 1) out float vAlpha;

void main()
{
    vec2 offs[6] = vec2[6](
        vec2(-1.0, -1.0), vec2( 1.0, -1.0), vec2( 1.0,  1.0),
        vec2(-1.0, -1.0), vec2( 1.0,  1.0), vec2(-1.0,  1.0)
    );
    vec2 corner = offs[gl_VertexIndex % 6];
    vec3 world = inWorldPos
               + pc.camRight.xyz * (corner.x * inSize)
               + pc.camUp.xyz    * (corner.y * inSize);

    vLocal = corner;
    vAlpha = inAlpha;
    gl_Position = pc.viewProj * vec4(world, 1.0);
}
