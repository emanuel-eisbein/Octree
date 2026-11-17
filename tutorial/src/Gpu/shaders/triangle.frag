#version 450

layout(location = 0) in vec2 vTexCoord;

layout(location = 0) out vec4 fragColor;

layout(binding = 0) uniform sampler2D uTexture;

void main()
{
    // Die Textur hat das Format *_SRGB, texture() liefert deshalb bereits
    // lineare Werte - genau das, was die sRGB-Swapchain erwartet.
    fragColor = texture(uTexture, vTexCoord);
}
