#version 450

// Set 0, Binding 0: Combined-Image-Sampler, so wie es
// PipelineFactory::create() fuer die texturierte Variante anlegt.
layout(set = 0, binding = 0) uniform sampler2D uTexture;

layout(location = 1) in vec2 vTexture;
layout(location = 2) in vec3 vColor;

layout(location = 0) out vec4 fragColor;
// ---------------------------------------------------------------------------------------------------------------------

void main()
{
    // Die Textur liegt als *_SRGB vor, das Sampling liefert also bereits
    // lineare Werte. Die Vertex-Farbe wurde im Vertex-Shader linearisiert.
    vec4 texel = texture(uTexture, vTexture);
    fragColor  = vec4(texel.rgb * vColor, texel.a);
}
// ---------------------------------------------------------------------------------------------------------------------
