#version 450

layout(location = 0) in vec2  vLocal;
layout(location = 1) in float vAlpha;
layout(location = 0) out vec4 outColor;

void main()
{
    float r2 = dot(vLocal, vLocal);
    if (r2 > 1.0) discard;
    float soft = (1.0 - r2);
    outColor = vec4(0.93, 0.98, 1.0, soft * vAlpha);
}
