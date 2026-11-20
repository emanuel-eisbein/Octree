
#include "QuadMesh.h"
#include "Gpu/Meshes/Mesh.h"
#include "Gpu/Vertices.h"

#include <cstdint>
#include <iterator>
#include <stdexcept>

namespace {

// --- Variante 1: Position + Farbe (triangle.vert/frag) -----------------------
constexpr Gpu::RenderPCVertex kQuadPC[] = 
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
constexpr Gpu::RenderPTCVertex kQuadPTC[] = 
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
constexpr Gpu::RenderPNTCVertex kQuadPNTC[] = 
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
//    if (!mBufferFactory) return;
    if (mEngine == nullptr || !mEngine->isValid()) return;
    auto factory = mEngine->bufferFactory();

    // Je nach VertexFormat zeigen die Zeiger auf die passenden Daten. Beide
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
            throw std::runtime_error("QuadMesh: unsupported vertex format for the vertex buffer!\n");
    }

    // 1. Staging-Buffer: host-sichtbar, nur als Zwischenstation.
    Buffer staging;
    if (!factory->createBuffer
    (
        vertexSize, 
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &staging, 
        vertexData, 
        vertexSize
    ))
    {
        // Ohne Staging laesst sich nichts hochladen. Ein Abbruch mit klarer
        // Meldung ist besser als spaeter Null-Handles im Draw-Befehl.
        throw std::runtime_error("Could not create the vertex staging buffer!\n");
    }

    // 2. Ziel: schneller Device-Speicher (VRAM).
    if (!factory->createBuffer
    (
        vertexSize,
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 
        &mVertices
    ))
    {
        factory->destroyBuffer(&staging);
        throw std::runtime_error("Could not create the vertex buffer!\n");
    }

    // 3. Kopieren und Staging wieder freigeben. Der Vertex-Shader liest die
    //    Daten im Vertex-Fetch, deshalb VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT.
    if (!factory->copyBuffer
    (
        staging.buffer, 
        mVertices.buffer, 
        vertexSize,
        VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT
    ))
    {
        factory->destroyBuffer(&staging);
        throw std::runtime_error("Could not copy the vertex data into device memory!\n");
    }

    factory->destroyBuffer(&staging);
}
//----------------------------------------------------------------------------------------------------------------------

void QuadMesh::createIndexBuffer()
{   
    if (mEngine == nullptr || !mEngine->isValid()) return;
    auto factory = mEngine->bufferFactory();

    // 1. Staging-Buffer: host-sichtbar, nur als Zwischenstation.
    Buffer staging;
    if (!factory->createBuffer
    (
        sizeof(kQuadIndices), 
        // Staging ist die Quelle der Kopie, deshalb TRANSFER_SRC (nicht
        // INDEX_BUFFER: das Flag gehoert an den Ziel-Buffer).
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &staging, 
        kQuadIndices, 
        sizeof(kQuadIndices)
    ))
    {
        throw std::runtime_error("Could not create the index staging buffer!\n");
    }

    // 2. Ziel: schneller Device-Speicher (VRAM).
    if (!factory->createBuffer
    (
        sizeof(kQuadIndices),
        VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 
        &mIndices
    ))
    {
        factory->destroyBuffer(&staging);
        throw std::runtime_error("Could not create the index buffer!\n");
    }

    // 3. Kopieren und Staging wieder freigeben. Der Index-Buffer wird im
    //    Index-Fetch gelesen - also INDEX_READ, nicht VERTEX_ATTRIBUTE_READ.
    if (!factory->copyBuffer
    (
        staging.buffer, 
        mIndices.buffer, 
        sizeof(kQuadIndices),
        VK_ACCESS_INDEX_READ_BIT
    ))
    {
        factory->destroyBuffer(&staging);
        throw std::runtime_error("Could not copy the index data into device memory!\n");
    }

    // Der Renderer fragt die Anzahl beim Draw ab; sie gehoert zum Mesh, nicht
    // zum Renderer, damit dort keine Geometrie-Details mehr bekannt sein muessen.
    mIndexCount = uint32_t(std::size(kQuadIndices));

    factory->destroyBuffer(&staging);
}
//----------------------------------------------------------------------------------------------------------------------

void QuadMesh::init()
{
    createVertexBuffer();
    createIndexBuffer();
    mMeshTyp = MeshTyp::QuadMesh;
}
//----------------------------------------------------------------------------------------------------------------------
