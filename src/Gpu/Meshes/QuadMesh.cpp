
#include "QuadMesh.h"
#include "Gpu/Meshes/Mesh.h"

#include <cstdint>
#include <iterator>
#include <stdexcept>

namespace {

// --- Variante 1: Position + Farbe (triangle.vert/frag) -----------------------
constexpr Gpu::Rendering::RenderPCVertex kQuadPC[] = 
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
constexpr Gpu::Rendering::RenderPTCVertex kQuadPTC[] = 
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
constexpr Gpu::Rendering::RenderPNTCVertex kQuadPNTC[] = 
{
    { { -0.9f, -0.9f, 0.0f }, {0.f, 0.f, 1.f}, { 0.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } },
    { { -0.9f,  0.9f, 0.0f }, {0.f, 0.f, 1.f}, { 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },
    { {  0.9f,  0.9f, 0.0f }, {0.f, 0.f, 1.f}, { 1.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },
    { {  0.9f, -0.9f, 0.0f }, {0.f, 0.f, 1.f}, { 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } }
};
//----------------------------------------------------------------------------------------------------------------------

// Ein Quad aus zwei Dreiecken: 0-1-2 und 0-2-3. Beide Varianten benutzen
// dieselbe Reihenfolge der Ecken.
constexpr uint16_t kQuadIndices[] = 
{
    0, 1, 2, 
    2, 3, 0 
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace ---------------------------------------------------------------------------------------------------------

using namespace Gpu::Meshes;

void QuadMesh::createVertexBuffer()
{
    // Je nach VertexFormat zeigen die Zeiger auf die passenden Daten. Alle
    // Arrays sind constexpr und haben dieselbe Eckreihenfolge.
    const void*   vertexData = nullptr;
    VkDeviceSize  vertexSize = 0;

    switch (mVertexFormat)
    {
        case VertexFormat::RenderPCVertex:
            vertexData = kQuadPC;
            vertexSize = sizeof(kQuadPC);
            break;

        case VertexFormat::RenderPTCVertex:
            vertexData = kQuadPTC;
            vertexSize = sizeof(kQuadPTC);
            break;

        case VertexFormat::RenderPNTCVertex:
            vertexData = kQuadPNTC;
            vertexSize = sizeof(kQuadPNTC);
            break;

        default:
            throw std::runtime_error("QuadMesh: unsupported vertex format for the vertex buffer!");
    }

    // Staging, Device-Buffer und Kopie stecken in der Basisklasse.
    uploadVertices(vertexData, vertexSize);
}
//----------------------------------------------------------------------------------------------------------------------

void QuadMesh::createIndexBuffer()
{
    uploadIndices(kQuadIndices, uint32_t(std::size(kQuadIndices)));
}
//----------------------------------------------------------------------------------------------------------------------

void QuadMesh::init()
{
    createVertexBuffer();
    createIndexBuffer();
    mMeshTyp = MeshTyp::QuadMesh;
}
//----------------------------------------------------------------------------------------------------------------------
