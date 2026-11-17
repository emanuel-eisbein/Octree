#version 450

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aColor;     // muss zur Pipeline passen

// Ausgabe an den Fragment-Shader; wird über das Dreieck interpoliert.
layout(location = 0) out vec3 vColor;

vec3 srgbToLinear(vec3 c)
{
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}
// ---------------------------------------------------------------------------------------------------------------------

void main()
{
    gl_Position = vec4(aPosition, 1.0);
    vColor      = srgbToLinear(aColor);
}
// ---------------------------------------------------------------------------------------------------------------------
