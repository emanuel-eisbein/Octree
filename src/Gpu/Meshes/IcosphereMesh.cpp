
#include "IcosphereMesh.h"
#include "Gpu/Meshes/Mesh.h"
#include "Graphics/Vertices.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

using namespace Graphics::Geometry;
using namespace Gpu::Meshes;

void IcosphereMesh::createVertexBuffer()
{
    using Vertex = Graphics::RenderPNVertex;

    if (mVertexFormat != VertexFormat::RenderPNVertex)
    {
        throw std::runtime_error("IcosphereMesh: unsupported vertex format for the vertex buffer!");
    }
    
    auto tmpVertices = mSphere.generatePoints();

    VkDeviceSize  vertexSize = tmpVertices.size() * sizeof(Vertex);
    std::vector<Vertex> data;
    data.reserve(tmpVertices.size());

    for (const auto& pos : tmpVertices) 
    {
        data.push_back({{pos.x, pos.y, pos.z}, {pos.x, pos.y, pos.z}}); 
    }

    // Staging, Device-Buffer und Kopie stecken in der Basisklasse.
    uploadVertices(data.data(), vertexSize);
}
//----------------------------------------------------------------------------------------------------------------------

void IcosphereMesh::createIndexBuffer()
{
    // Die Icosphere rechnet mit 32-Bit-Indizes; Mesh::uploadIndices und der
    // Renderer (VK_INDEX_TYPE_UINT16) erwarten aber 16-Bit-Indizes. Ohne die
    // Umwandlung werden nur count * 2 Bytes kopiert und jeder Index als zwei
    // falsche 16-Bit-Werte interpretiert ("zerbrochene" Dreiecke).
    const auto triangles = mSphere.generateTriangles(true);

    if (!triangles.empty())
    {
        const uint32_t maxIndex = *std::max_element(triangles.begin(), triangles.end());

        if (maxIndex > uint32_t(std::numeric_limits<uint16_t>::max()))
        {
            throw std::runtime_error("IcosphereMesh: too many vertices for 16-bit indices!");
        }
    }

    std::vector<uint16_t> indices;
    indices.reserve(triangles.size());

    for (const uint32_t index : triangles)
    {
        indices.push_back(uint16_t(index));
    }

    uploadIndices(indices.data(), uint32_t(indices.size()));
}
//----------------------------------------------------------------------------------------------------------------------

void IcosphereMesh::init()
{
    mSphere = Icosphere(4, true);
    createVertexBuffer();
    createIndexBuffer();
    mMeshTyp = MeshTyp::SphereMesh;
}
//----------------------------------------------------------------------------------------------------------------------
