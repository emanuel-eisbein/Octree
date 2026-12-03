
#include "Mesh.h"
#include "Gpu/VulkanEngine.h"
#include "Gpu/BufferFactory.h"

#include <cassert>
#include <stdexcept>
#include <cstring>

using namespace Gpu::Meshes;

Mesh::Mesh(const VulkanEngine* engine, VertexFormat vertexFormat)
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

void Mesh::uploadBuffer
(
    const void*        data,
    VkDeviceSize       size,
    VkBufferUsageFlags usage,
    VkAccessFlags      dstAccess,
    Buffer*            target
){
    if (data == nullptr || size == 0 || target == nullptr)
    {
        throw std::runtime_error("Mesh: invalid buffer upload request");
    }

    assert(mEngine != nullptr);
    assert(mEngine->isValid());

    BufferFactory* factory = mEngine->bufferFactory();

    // 1. Staging-Buffer: host-sichtbar, nur als Zwischenstation.
    Buffer staging;
    if (!factory->createBuffer
    (
        size,
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &staging
    ))
    {
        throw std::runtime_error("Mesh: could not create the staging buffer");
    }
    std::memcpy(staging.mappedMemory, data, size_t(size));

    // 2. Ziel: schneller Device-Speicher (VRAM). TRANSFER_DST kommt dazu,
    //    weil der Inhalt gleich per vkCmdCopyBuffer hineinkopiert wird.
    if (!factory->createBuffer
    (
        size,
        usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
        target
    ))
    {
        factory->destroyBuffer(&staging);
        throw std::runtime_error("Mesh: could not create the device buffer");
    }

    // 3. Kopieren. Schlaegt das fehl, ist das Ziel halb fertig und wird
    //    ebenfalls freigegeben - sonst blieben Buffer und Speicher zurueck.
    //    Der Staging-Buffer wurde per memcpy geschrieben, deshalb HOST_WRITE
    //    als Quelle; das Ziel wird im Vertex-Input gelesen.
    if (!factory->copyBuffer
    (
        staging.buffer, 
        target->buffer, 
        size,
        VK_PIPELINE_STAGE_HOST_BIT,
        VK_ACCESS_HOST_WRITE_BIT,
        VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
        dstAccess,
        mEngine->graphicsQueue(),
        mEngine->graphicsQueueFamilyIndex()
    ))
    {
        factory->destroyBuffer(&staging);
        factory->destroyBuffer(target);
        throw std::runtime_error("Mesh: could not copy the buffer into device memory");
    }

    factory->destroyBuffer(&staging);
}
//----------------------------------------------------------------------------------------------------------------------

void Mesh::uploadVertices(const void* data, VkDeviceSize size)
{
    uploadBuffer
    (
        data,
        size,
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT,
        &mVertices
    );
}
//----------------------------------------------------------------------------------------------------------------------

void Mesh::uploadIndices(const void* data, uint32_t count)
{
    if (data == nullptr || count == 0)
    {
        throw std::runtime_error("Mesh: invalid index upload request");
    }

    uploadBuffer
    (
        data,
        VkDeviceSize(count) * sizeof(uint16_t),
        VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
        VK_ACCESS_INDEX_READ_BIT,
        &mIndices
    );

    // Der Renderer fragt die Anzahl beim Draw ab; sie gehoert zum Mesh, nicht
    // zum Renderer, damit dort keine Geometrie-Details bekannt sein muessen.
    mIndexCount = count;
}
//----------------------------------------------------------------------------------------------------------------------
