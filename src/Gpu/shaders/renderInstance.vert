#version 450

// Instanz-Rendering fuer die Simulation.
//
// Das Mesh (eine Kugel) wird pro Atom einmal gezeichnet. Die Instanzdaten
// kommen aus dem Output-Buffer der Simulation (publish.comp):
//
//   location 3 = Position (wird hier gelesen)
//
// Geschwindigkeit und Beschleunigung liegen im selben Buffer
// (RenderInstanceVertex) und stehen fuer spaetere Einfaerbung oder
// Bewegungsdarstellung bereit. Die Position verschiebt die Kugel an den
// Atomort.

// Push-Constants: zwei Matrizen (128 Byte) und der Kugelradius.
//
// Der Fragment-Block (renderPN.frag) beginnt bei Offset 128 und ist 80 Byte
// gross. scale liegt deshalb dahinter bei Offset 208: So bleibt der
// Fragment-Block auf einer 16-Byte-Grenze und es entsteht keine Luecke.
layout(push_constant) uniform PushConstants
{
    mat4 pv;     // Offset   0
    mat4 rot;    // Offset  64

    layout(offset = 208)
    float scale; // Offset 208
} pc;

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;

layout(location = 2) in vec3 aInstancePosition;
layout(location = 3) in vec3 aInstanceVelosety;

layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec3 vWorldPosition;
layout(location = 2) out vec3 vBaseColor;
// ---------------------------------------------------------------------------------------------------------------------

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
    // Mesh-Position plus Instanz-Offset. Die Modellmatrix skaliert beides
    // gemeinsam in den sichtbaren Bereich.
    const vec3  local   = aPosition * pc.scale + aInstancePosition;
    const float vSquare = dot(aInstanceVelosety, aInstanceVelosety) * 0.005f;

    gl_Position = pc.pv * pc.rot * vec4(local, 1.0);

    // Normale nur drehen/skalieren, nicht verschieben. Die Fragment-Stufe
    // normalisiert sie anschliessend wieder.
    vNormal = mat3(pc.rot) * aNormal;

    vWorldPosition = (pc.rot * vec4(local, 1.0)).xyz;

    vBaseColor = palette(vSquare);
}
// ---------------------------------------------------------------------------------------------------------------------
