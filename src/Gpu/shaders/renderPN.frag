#version 450

// Einfaches gerichtetes Licht (Lambert) fuer die PN-Variante.
//
// Die Normale kommt bereits in den Weltraum gedreht aus dem Vertex-Shader
// (mat3(pc.rot) * aNormal). Interpoliert wird sie im Fragment wieder auf
// Laenge 1 gebracht, weil lineare Interpolation sie sonst verkuerzt.
layout(location = 0) in vec3 vNormal;
layout(location = 0) out vec4 fragColor;
// ---------------------------------------------------------------------------------------------------------------------

void main()
{
    const vec3 normal = normalize(vNormal);

    // Richtung von der Flaeche zur Lichtquelle (Weltraum). Sie liegt schraeg
    // oben links vor der Kamera, damit die sichtbare Seite hell wird.
    const vec3 lightDirection = normalize(vec3(-0.4, 0.8, 0.6));

    // Lambert: je kleiner der Winkel zwischen Normale und Licht, desto heller.
    // Rueckseiten (dot < 0) bekommen kein direktes Licht.
    const float diffuse = max(dot(normal, lightDirection), 0.0);

    // Grundfarbe und Umgebungslicht, damit die Schattenseite nicht komplett
    // schwarz ist.
    const vec3  baseColor = vec3(0.85, 0.42, 0.15);
    const float ambient   = 0.20;

    fragColor = vec4(baseColor * (ambient + diffuse), 1.0);
}
// ---------------------------------------------------------------------------------------------------------------------
