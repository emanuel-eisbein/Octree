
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

    // Icosphere::generateTriangles() liefert die Dreiecke im Uhrzeigersinn.
    // Die Pipeline cullt mit VK_FRONT_FACE_COUNTER_CLOCKWISE die Rueckseiten
    // weg; ohne das Umdrehen der beiden letzten Indizes wird die Vorderseite
    // gecullt und man sieht die Innenseite der hinteren Halbkugel (deren
    // Normalen zeigen dann vom Betrachter weg).
    for (size_t i = 0; i + 2 < triangles.size(); i += 3)
    {
        indices.push_back(uint16_t(triangles[i]));
        indices.push_back(uint16_t(triangles[i + 2]));
        indices.push_back(uint16_t(triangles[i + 1]));
    }

    uploadIndices(indices.data(), uint32_t(indices.size()));
}
//----------------------------------------------------------------------------------------------------------------------

void IcosphereMesh::init()
{
    createVertexBuffer();
    createIndexBuffer();
    mMeshTyp = MeshTyp::SphereMesh;
}
//----------------------------------------------------------------------------------------------------------------------
