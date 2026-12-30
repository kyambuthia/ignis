#version 450

layout(set = 0, binding = 0) uniform sampler2D uField;

layout(push_constant) uniform WaterPush {
    mat4  viewProj;
    vec4  cursorInfo;   // xy = cursorUV, z = brushRadius, w = cursorMode
    vec4  params;       // x = time, y = gridW, z = gridH, w = heightScale
} pc;

layout(location = 0) out vec2 vUV;
layout(location = 1) out vec3 vWorldPos;

void main()
{
    uint cellsX = uint(pc.params.y) - 1u;
    uint quadIdx = uint(gl_VertexIndex) / 6u;
    uint corner  = uint(gl_VertexIndex) % 6u;

    uint qx = quadIdx % cellsX;
    uint qy = quadIdx / cellsX;

    // 2 triangles per quad: (0,0)-(1,0)-(1,1) and (0,0)-(1,1)-(0,1)
    uvec2 offs[6] = uvec2[6](
        uvec2(0u, 0u), uvec2(1u, 0u), uvec2(1u, 1u),
        uvec2(0u, 0u), uvec2(1u, 1u), uvec2(0u, 1u)
    );
    uvec2 vtx = uvec2(qx, qy) + offs[corner];

    vec2 uv = vec2(vtx) / vec2(pc.params.y - 1.0, pc.params.z - 1.0);
    vec4 field = textureLod(uField, uv, 0.0);

    float h = max(field.r, field.g) * pc.params.w;
    vec3 worldPos = vec3((uv.x - 0.5) * 2.6666667, h, (uv.y - 0.5) * 2.0);

    vUV = uv;
    vWorldPos = worldPos;
    gl_Position = pc.viewProj * vec4(worldPos, 1.0);
}
