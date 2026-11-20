#version 450

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;   // muss zur Pipeline passen
layout(location = 2) in vec2 aTexture;
layout(location = 3) in vec3 aColor;

// Ausgaben an den Fragment-Shader; werden ueber das Dreieck interpoliert.
layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec2 vTexture;
layout(location = 2) out vec3 vColor;

vec3 srgbToLinear(vec3 c)
{
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}
// ---------------------------------------------------------------------------------------------------------------------

void main(/*wie temporäre uniforms z.B. matritzen const mat4x4&*/)
{
     
    gl_Position = vec4(aPosition, 1.0);
    vNormal     = aNormal;
    vTexture    = aTexture;
    vColor      = srgbToLinear(aColor);
}
// ---------------------------------------------------------------------------------------------------------------------
