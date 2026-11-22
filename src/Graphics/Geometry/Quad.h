#pragma once

#include "Graphics/Vertices.h"

#include <cstdint>

namespace Graphics::Geometry { //---------------------------------------------------------------------------------------

// --- Variante 1: Position + Farbe (triangle.vert/frag) -----------------------
constexpr RenderPCVertex QuadPC[] = 
{
    { { -0.9f, -0.9f, 0.0f }, {0.0f, 1.0f, 0.0f } },
    { { -0.9f,  0.9f, 0.0f }, {1.0f, 0.0f, 0.0f } },
    { {  0.9f,  0.9f, 0.0f }, {0.0f, 1.0f, 0.0f } },
    { {  0.9f, -0.9f, 0.0f }, {0.0f, 0.0f, 1.0f } }
};
//----------------------------------------------------------------------------------------------------------------------

// --- Variante 2: Position + Texturkoordinate + Farbe (textured.vert/frag) ----
//
// Die Texturkoordinaten sind so gewaehlt, dass das Bild aufrecht erscheint:
// Die erste Pixelzeile einer Bilddatei liegt oben, in Vulkan ist v = 0 aber
// oben im Bild. Die unteren Ecken bekommen deshalb v = 1.
//
// Die Farbe ist weiss, damit die Textur unveraendert durchkommt; der
// Fragment-Shader multipliziert Textur und Vertex-Farbe.
constexpr RenderPTCVertex QuadPTC[] = 
{
    { { -0.9f, -0.9f, 0.0f }, { 0.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } },
    { { -0.9f,  0.9f, 0.0f }, { 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },
    { {  0.9f,  0.9f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },
    { {  0.9f, -0.9f, 0.0f }, { 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } }
};
//----------------------------------------------------------------------------------------------------------------------

// --- Variante 3: Position + Normale + Texturkoordinate + Farbe (textured.vert/frag) ----
//
// Die Texturkoordinaten sind so gewaehlt, dass das Bild aufrecht erscheint:
// Die erste Pixelzeile einer Bilddatei liegt oben, in Vulkan ist v = 0 aber
// oben im Bild. Die unteren Ecken bekommen deshalb v = 1.
//
// Die Farbe ist weiss, damit die Textur unveraendert durchkommt; der
// Fragment-Shader multipliziert Textur und Vertex-Farbe.
constexpr RenderPNTCVertex QuadPNTC[] = 
{
    { { -0.9f, -0.9f, 0.0f }, {0.f, 0.f, 1.f}, { 0.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } },
    { { -0.9f,  0.9f, 0.0f }, {0.f, 0.f, 1.f}, { 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },
    { {  0.9f,  0.9f, 0.0f }, {0.f, 0.f, 1.f}, { 1.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },
    { {  0.9f, -0.9f, 0.0f }, {0.f, 0.f, 1.f}, { 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } }
};
//----------------------------------------------------------------------------------------------------------------------

// Ein Quad aus zwei Dreiecken: 0-1-2 und 0-2-3. Beide Varianten benutzen
// dieselbe Reihenfolge der Ecken.
constexpr uint16_t QuadIndices[] = 
{
    0, 1, 2, 
    2, 3, 0 
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Graphics::Geometry --------------------------------------------------------------------------------------
