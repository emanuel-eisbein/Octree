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

// Push-Constants: zwei Matrizen (128 Byte) und der Kugelradius. Die
// Lichtparameter liegen im Storage-Buffer, deshalb folgt scale direkt hinter
// den Matrizen.
layout(push_constant) uniform PushConstants
{
    mat4 pv;     // Offset   0
    mat4 rot;    // Offset  64

    layout(offset = 128)
    float scale; // Offset 128
} pc;

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;

layout(location = 2) in vec3 aInstancePosition;
layout(location = 3) in vec3 aInstanceVelosety;

layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec3 vWorldPosition;
layout(location = 2) out vec3 vBaseColor;
// ---------------------------------------------------------------------------------------------------------------------

// Die Lichtparameter kommen aus einem host-sichtbaren, gemappten Storage-
// Buffer (Gpu::GpuArray<LightParameter>). std430 passt exakt zum C++-Struct:
// Jede vec3 beginnt auf einer 16-Byte-Grenze, der folgende float fuellt die
// Luecke. Der Vertex-Shader bekommt nur noch seine Matrizen und scale.
layout(set = 0, binding = 0, std430) readonly buffer LightBlock
{
    vec3  lightColor;
    float ambientStrength; 
    vec3  ambientColor;
    float diffuseStrength; 
    vec3  midColor1;
    float specularStrength;
    vec3  lightDirection;
    float shininess;       
    vec3  cameraPosition;
    float lightStrength;  
    float midColor2R, midColor2G, midColor2B; 
    float lowColorR, lowColorG, lowColorB;
    float heightColorR, heightColorG, heightColorB; 
    float maxValue;
} light;
// ---------------------------------------------------------------------------------------------------------------------

vec3 palette(float vSquare)
{
     // color
    float t = vSquare / light.maxValue;
    t = 1 - exp(-t);

    if ( t < 0.5)
    {
        return mix(vec3(light.lowColorR, light.lowColorG, light.lowColorB), light.midColor1, t * 2);
    }
    if ( t < 0.75)
    {
        return mix(light.midColor1, vec3(light.midColor2R, light.midColor2G, light.midColor2B), (t - 0.5) * 4);
    }
   
    return mix
    (
        vec3(light.midColor2R, light.midColor2G, light.midColor2B), 
        vec3(light.heightColorR, light.heightColorG, light.heightColorB), 
        (t - 0.75f) * 4
    );
}
// ---------------------------------------------------------------------------------------------------------------------

void main()
{
    // Mesh-Position plus Instanz-Offset. Die Modellmatrix skaliert beides
    // gemeinsam in den sichtbaren Bereich.
    const vec3  local   = aPosition * pc.scale + aInstancePosition;
    const float vSquare = dot(aInstanceVelosety, aInstanceVelosety);

    gl_Position = pc.pv * pc.rot * vec4(local, 1.0);

    // Normale nur drehen/skalieren, nicht verschieben. Die Fragment-Stufe
    // normalisiert sie anschliessend wieder.
    vNormal = mat3(pc.rot) * aNormal;

    vWorldPosition = (pc.rot * vec4(local, 1.0)).xyz;

    vBaseColor = palette(vSquare);
}
// ---------------------------------------------------------------------------------------------------------------------
