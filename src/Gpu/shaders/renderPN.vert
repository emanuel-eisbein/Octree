#version 450

// Push-Constants: zwei Matrizen (128 Byte). Reihenfolge und Groesse muessen
// zu Gpu::PushConstants in PushConstants.h passen.
layout(push_constant) uniform PushConstants
{
    mat4 pv;  // Projektion * View
    mat4 rot;  // Rotation (Modell)
} pc;

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;   // muss zur Pipeline passen

// Ausgaben an den Fragment-Shader; werden ueber das Dreieck interpoliert.
layout(location = 0) out vec3 vNormal;
// Weltposition fuer den Specular-Term: der Blickvektor haengt vom Ort auf der
// Oberflaeche ab, nicht nur von der Objektrotation.
layout(location = 1) out vec3 vWorldPosition;
layout(location = 2) out vec3 vColor;

vec3 palette(float vSquare)
{
     // color
    float t = vSquare;
    t = 1 - exp(-t);

    if ( t < 0.5)
    {
        return mix(vec3(0.0f, 0.0f, 1.0f), vec3(0.0f, 1.0f, 0.0f), t * 2);
    }
    if ( t < 0.75)
    {
        return mix(vec3(0.0f, 1.0f, 0.0f), vec3(1.0f, 1.0f, 0.0f), (t - 0.5) * 4);
    }
   
    return mix(vec3(1.0f, 1.0f, 0.0f), vec3(1.0f, 0.0f, 0.0f), (t - 0.75f) * 4);
}
// ---------------------------------------------------------------------------------------------------------------------

void main()
{
    // Erst die Objektmatrix (Modell -> Welt), dann View und Projektion in
    // einem Schritt (Welt -> Clip). Die Matrizen kommen pro Draw als
    // Push-Constants, nicht als Uniform-Buffer.
    gl_Position = pc.pv * pc.rot * vec4(aPosition, 1.0);

    // Normale nur drehen/skalieren, nicht verschieben: mat3 nimmt die obere
    // linke 3x3-Matrix, die Translation bleibt damit aussen vor.
    vNormal = mat3(pc.rot) * aNormal;

    // Modell -> Welt, ebenfalls als 4x4, damit die Translation mitkommt.
    vWorldPosition = (pc.rot * vec4(aPosition, 1.0)).xyz;
    vColor = palette(log(2));
}
// ---------------------------------------------------------------------------------------------------------------------
