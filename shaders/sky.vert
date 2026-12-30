#version 450

layout(location = 0) out vec2 vNDC;

void main()
{
    vec2 uv = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    vec2 ndc = uv * 2.0 - 1.0;
    vNDC = ndc;
    gl_Position = vec4(ndc, 0.9999, 1.0);
}
