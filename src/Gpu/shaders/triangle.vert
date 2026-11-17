#version 450

layout(location = 0) in vec3 aPosition;

// Ausgabe an den Fragment-Shader; wird über das Dreieck interpoliert.
layout(location = 0) out vec3 vColor;

vec3 srgbToLinear(vec3 c)
{
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}

void main()
{
    // gl_VertexIndex ist das Gegenstück zu [[vertex_id]] in Metal.
    const vec3 cornerColors[3] = vec3[3](
        vec3(1.0, 0.0, 0.0),   // Ecke 0: rot
        vec3(0.0, 1.0, 0.0),   // Ecke 1: grün
        vec3(0.0, 0.0, 1.0)    // Ecke 2: blau
    );

    gl_Position = vec4(aPosition, 1.0);
    vColor = srgbToLinear(cornerColors[gl_VertexIndex]);
}