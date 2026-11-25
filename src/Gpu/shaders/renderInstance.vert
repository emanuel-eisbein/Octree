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

// Push-Constants: zwei Matrizen (128 Byte), wie bei renderPN.vert.
// rot enthaelt hier Rotation und den Skalierungsfaktor, der die Atom-
// positionen in den sichtbaren Bereich bringt.
layout(push_constant) uniform PushConstants
{
    mat4 pv;
    mat4 rot;
    float scale;
} pc;

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;

layout(location = 3) in vec3 aInstancePosition;

layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec3 vWorldPosition;
// ---------------------------------------------------------------------------------------------------------------------

void main()
{
    // Mesh-Position plus Instanz-Offset. Die Modellmatrix skaliert beides
    // gemeinsam in den sichtbaren Bereich.
    const vec3 local = aPosition * pc.scale + aInstancePosition;

    gl_Position = pc.pv * pc.rot * vec4(local, 1.0);

    // Normale nur drehen/skalieren, nicht verschieben. Die Fragment-Stufe
    // normalisiert sie anschliessend wieder.
    vNormal = mat3(pc.rot) * aNormal;

    vWorldPosition = (pc.rot * vec4(local, 1.0)).xyz;
}
// ---------------------------------------------------------------------------------------------------------------------
