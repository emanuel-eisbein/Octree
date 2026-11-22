
#include "CubeMesh.h"
#include "Gpu/Meshes/Mesh.h"
#include "Graphics/Geometry/Cube.h"

#include <cstdint>
#include <iterator>
#include <stdexcept>

using namespace Graphics::Geometry;
using namespace Gpu::Meshes;

void CubeMesh::createVertexBuffer()
{
    // Der Wuerfel liegt bisher nur als PNTC vor. Weitere Formate koennen
    // spaeter analog zu QuadMesh ergaenzt werden.
    if (mVertexFormat != VertexFormat::RenderPNTCVertex)
    {
        throw std::runtime_error("CubeMesh: unsupported vertex format for the vertex buffer!");
    }

    uploadVertices(CubePNTC, sizeof(CubePNTC));
}
//----------------------------------------------------------------------------------------------------------------------

void CubeMesh::createIndexBuffer()
{
    uploadIndices(CubeIndices, uint32_t(std::size(CubeIndices)));
}
//----------------------------------------------------------------------------------------------------------------------

void CubeMesh::init()
{
    createVertexBuffer();
    createIndexBuffer();
    mMeshTyp = MeshTyp::CubeMesh;
}
//----------------------------------------------------------------------------------------------------------------------
