#version 450

// Glänzendes Blinn-Phong für die PN-Variante: Ambient + Lambert-Diffuse +
// scharfer weißer Highlight.
//
// Die Normale kommt bereits in den Weltraum gedreht aus dem Vertex-Shader
// (mat3(pc.rot) * aNormal). Interpoliert wird sie im Fragment wieder auf
// Länge 1 gebracht, weil lineare Interpolation sie sonst verkürzt.
layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec3 vWorldPosition;
layout(location = 2) in vec3 vBaseColor;
layout(location = 0) out vec4 fragColor;

// Der Block beginnt bei Offset 128 und ist mit 5x (vec3 + float) exakt 80 Byte
// gross: Jede vec3 liegt auf einer 16-Byte-Grenze, der folgende float fuellt
// die Luecke. Die Vertex-Stufe legt ihren scale-Wert dahinter bei Offset 208.
layout(push_constant) uniform PushConstants
{
    layout(offset = 128)
    vec3  lightColor;
    float ambientStrength; 
    vec3  ambientColor;
    float diffuseStrength; 
    vec3  baseColor;
    float specularStrength;
    vec3  lightDirection;
    float shininess;       
    vec3  cameraPosition;
    float lightStrength;   
} pc;
// ---------------------------------------------------------------------------------------------------------------------

void main()
{
    // Kamera kommt als Push-Constant (Default 0,0,4; Blick entlang -Z). Der
    // Blickvektor zeigt pro Fragment von der Oberfläche zur Kamera.
    const vec3 cameraPosition = pc.cameraPosition;

    // 2. Normalen und Materialfarbe
    vec3 N = normalize(vNormal);
    vec3 L = normalize(pc.lightDirection);
    vec3 V = normalize(cameraPosition - vWorldPosition);

    // 3. Ambient
    //vec3 ambient = pc.ambientColor * pc.baseColor * pc.ambientStrength;
    vec3 ambient = pc.ambientColor * vBaseColor * pc.ambientStrength;
    //vBaseColor

    // 4. Diffuse (Lambert)
    float NdotL = max(dot(N, L), 0.0f);

    //vec3 diffuse = NdotL * pc.lightColor * pc.baseColor * pc.diffuseStrength;
    vec3 diffuse = NdotL * pc.lightColor * vBaseColor * pc.diffuseStrength;

    // 5. Specular (Blinn-Phong): Half-Vector aus Licht- und Blickrichtung.
    // Nur auf der beleuchteten Seite, sonst glänzt auch die Schattenseite.
    vec3 H = normalize(L + V);

    float spec = 0.0f;

    if (NdotL > 0.0f)
    {
        spec = pow(max(dot(N, H), 0.0f), pc.shininess);
    }

    vec3 specular = spec * pc.specularStrength * pc.lightColor;

    // 6. Tiefenwirkung: weiter hinten liegende Kugeln werden dunkler. Der
    // Abstand zur Kamera waechst nach hinten; der Bereich 2..6 deckt die
    // normalisierten Atompositionen (etwa -1..1) bei Kamera-z = 4 ab.
    const float cameraDistance = length(cameraPosition - vWorldPosition);
    const float depth          = clamp((cameraDistance - 2.0f) / 4.0f, 0.0f, 1.0f);
    const float depthShade     = mix(1.0f, 0.35f, depth);

    // 7. Final color
    vec3 finalColor = (ambient + diffuse + specular) * pc.lightStrength * depthShade;
    finalColor = clamp(finalColor, 0.0f, 1.0f);

    fragColor = vec4(finalColor, 1.0);
}
// ---------------------------------------------------------------------------------------------------------------------
