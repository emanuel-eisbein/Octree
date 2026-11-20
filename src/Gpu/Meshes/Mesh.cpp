
#include "Mesh.h"
#include "Gpu/VulkanEngine.h"

using namespace Gpu::Meshes;

Mesh::Mesh(VulkanEngine* engine, VertexFormat vertexFormat)
: mEngine(engine)
, mVertexFormat(vertexFormat)
{}
//----------------------------------------------------------------------------------------------------------------------

Mesh::~Mesh()
{
    if(mEngine != nullptr && mEngine->isValid())
    {
        auto* factory = mEngine->bufferFactory();

        factory->destroyBuffer(&mVertices);
        factory->destroyBuffer(&mIndices);
    }

    mMeshTyp      = MeshTyp::NoType;
    mVertexFormat = VertexFormat::NoVertex;
}
//----------------------------------------------------------------------------------------------------------------------
