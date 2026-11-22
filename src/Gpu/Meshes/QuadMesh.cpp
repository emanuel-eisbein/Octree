
#include "QuadMesh.h"
#include "Gpu/Meshes/Mesh.h"
#include "Graphics/Geometry/Quad.h"

#include <cstdint>
#include <iterator>
#include <stdexcept>

using namespace Graphics::Geometry;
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
            vertexData = QuadPC;
            vertexSize = sizeof(QuadPC);
            break;

        case VertexFormat::RenderPTCVertex:
            vertexData = QuadPTC;
            vertexSize = sizeof(QuadPTC);
            break;

        case VertexFormat::RenderPNTCVertex:
            vertexData = QuadPNTC;
            vertexSize = sizeof(QuadPNTC);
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
    uploadIndices(QuadIndices, uint32_t(std::size(QuadIndices)));
}
//----------------------------------------------------------------------------------------------------------------------

void QuadMesh::init()
{
    createVertexBuffer();
    createIndexBuffer();
    mMeshTyp = MeshTyp::QuadMesh;
}
//----------------------------------------------------------------------------------------------------------------------
