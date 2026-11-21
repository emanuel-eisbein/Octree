#version 450

// Push-Constants: zwei Matrizen (128 Byte). Reihenfolge und Groesse muessen
// zu Gpu::PushConstants in PushConstants.h passen.
layout(push_constant) uniform PushConstants
{
    mat4 pvm;  // Projektion * View * Modell
//    mat4 rot;  // Rotation
} pc;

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

void main()
{
    // Erst die Objektmatrix (Modell -> Welt), dann View und Projektion in
    // einem Schritt (Welt -> Clip). Die Matrizen kommen pro Draw als
    // Push-Constants, nicht als Uniform-Buffer.
    gl_Position = pc.pvm * vec4(aPosition, 1.0);

    //gl_Position = vec4(aPosition, 1.0);

    // Normale nur drehen/skalieren, nicht verschieben: mat3 nimmt die obere
    // linke 3x3-Matrix, die Translation bleibt damit aussen vor.
    //vNormal     = mat3(pc.rot) * aNormal;
    vNormal     = aNormal;
    vTexture    = aTexture;
    vColor      = srgbToLinear(aColor);
}
// ---------------------------------------------------------------------------------------------------------------------
