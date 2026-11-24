#version 450

// Glänzendes Blinn-Phong für die PN-Variante: Ambient + Lambert-Diffuse +
// scharfer weißer Highlight.
//
// Die Normale kommt bereits in den Weltraum gedreht aus dem Vertex-Shader
// (mat3(pc.rot) * aNormal). Interpoliert wird sie im Fragment wieder auf
// Länge 1 gebracht, weil lineare Interpolation sie sonst verkürzt.
layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec3 vWorldPosition;
layout(location = 0) out vec4 fragColor;
// ---------------------------------------------------------------------------------------------------------------------

void main()
{
    // 1. Licht- und Materialparameter
    vec3 lightColor   = vec3(1.0f, 1.0f, 1.0f);
    vec3 ambientColor = vec3(1.0f, 1.0f, 1.0f);

    // Ambient bewusst niedrig, damit die Schattenseite dunkel bleibt und der
    // Glanz stärker wirkt. Diffuse deutlich unter 1, damit die Grundfarbe nicht
    // schon im Grünen sättigt und der weiße Highlight sichtbar bleibt.
    float ambientStrength  = 0.08f;
    float diffuseStrength  = 0.75f;
    float specularStrength = 0.7f;
    float shininess        = 110.0f;  // hoch = kleiner, scharfer Glanzpunkt
    float lightStrength    = 1.0f;

    vec3 lightDirection = vec3(-0.5f, 0.8f, 1.0f);

    // Kamera sitzt fest bei (0,0,4), Blick entlang -Z (siehe
    // TransformController: mZoom = 4). Der Blickvektor zeigt pro Fragment von
    // der Oberfläche zur Kamera.
    const vec3 cameraPosition = vec3(0.0f, 0.0f, 4.0f);

    // 2. Normalen und Materialfarbe
    vec3 N = normalize(vNormal);
    vec3 L = normalize(lightDirection);
    vec3 V = normalize(cameraPosition - vWorldPosition);

    // Sattes, aber nicht grelles Grün als Grundfarbe; der Glanz bleibt weiß
    // und setzt sich davon ab.
    //const vec3 baseColor = vec3(0.02f, 0.85f, 0.02f);
    const vec3 baseColor = vec3(1.f, 0.f, 0.f);

    // 3. Ambient
    vec3 ambient = ambientColor * baseColor * ambientStrength;

    // 4. Diffuse (Lambert)
    float NdotL = max(dot(N, L), 0.0f);

    vec3 diffuse = NdotL * lightColor * baseColor * diffuseStrength;

    // 5. Specular (Blinn-Phong): Half-Vector aus Licht- und Blickrichtung.
    // Nur auf der beleuchteten Seite, sonst glänzt auch die Schattenseite.
    vec3 H = normalize(L + V);

    float spec = 0.0f;

    if (NdotL > 0.0f)
    {
        spec = pow(max(dot(N, H), 0.0f), shininess);
    }

    vec3 specular = spec * specularStrength * lightColor;

    // 6. Final color
    vec3 finalColor = (ambient + diffuse + specular) * lightStrength;
    finalColor = clamp(finalColor, 0.0f, 1.0f);

    fragColor = vec4(finalColor, 1.0);
}
// ---------------------------------------------------------------------------------------------------------------------
