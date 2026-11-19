
#include "Mesh.h"

using namespace Gpu;

Mesh::Mesh
(
    VkDevice device, 
    VkPhysicalDevice physicalDevice,
    VkCommandPool pool,
    VkQueue queue
)
: mBufferFactory(std::make_unique<BufferFactory>(device, physicalDevice))
, mCommandPool(pool)
, mQueue(queue)
{}
//----------------------------------------------------------------------------------------------------------------------

Mesh::~Mesh()
{
    if (mBufferFactory)
    {
        mBufferFactory->destroyBuffer(&mVertices);
        mBufferFactory->destroyBuffer(&mIndices);

        mBufferFactory.reset(nullptr);
    }

    mMeshTyp = MeshTyp::NoType;
}
//----------------------------------------------------------------------------------------------------------------------
