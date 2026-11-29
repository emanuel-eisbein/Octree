#include "InOutPutManager.h"

#include "Gpu/VulkanEngine.h"
#include "Gpu/BufferFactory.h"
#include <cassert>
#include <cstring>
#include <utility>
#include <vulkan/vulkan_core.h>

namespace Simulation { //-----------------------------------------------------------------------------------------------

InOutPutManager::InOutPutManager(VulkanEngine* engine, uint32_t nInstances)
: mEngine(engine)
, mIsValid(engine != nullptr)
//, mCompute(isValid() ? engine->computeContext() : nullptr)
{
    if(!isValid()) return;

    mIsValid = buildStagingBuffer(nInstances);

    if(!isValid())
    {
        assert(mEngine->bufferFactory() != nullptr);
        mEngine->bufferFactory()->destroyBuffer(&mGpuStagingInstances);
        return;
    }

    mIsValid = buildGpuBuffer(nInstances);

    if(!isValid())
    {
        assert(mEngine->bufferFactory() != nullptr);
        mEngine->bufferFactory()->destroyBuffer(&mGpuInstances);
        return;
    }
}
//----------------------------------------------------------------------------------------------------------------------

InOutPutManager::~InOutPutManager()
{
    if (mEngine != nullptr)
    {
        assert(mEngine->bufferFactory() != nullptr);
        mEngine->bufferFactory()->destroyBuffer(&mGpuInstances);
        mEngine->bufferFactory()->destroyBuffer(&mGpuStagingInstances);
    }
}
//----------------------------------------------------------------------------------------------------------------------

bool InOutPutManager::swapInstances(GpuBuffer& buffer)
{
    if (mGpuInstances.size != buffer.size) return false;
    if (mGpuInstances.buffer == VK_NULL_HANDLE) return false;
    if (buffer.buffer == VK_NULL_HANDLE) return false;

    // Nicht nur das Memory-Handle tauschen: vkBindBufferMemory bindet den
    // Speicher dauerhaft an einen konkreten VkBuffer. Ein Tausch der
    // Memory-Handles wuerde den Renderer weiterhin auf den alten (leeren)
    // VkBuffer zeigen lassen - alle Instanzen landen dann bei (0,0,0).
    // Der komplette Buffer wird getauscht, damit der Renderer den Buffer mit
    // den hochgeladenen Daten sieht und der naechste Upload in den alten
    // Renderer-Buffer schreibt (Double-Buffering).
    std::swap(mGpuInstances, buffer);
    return true;
}
//----------------------------------------------------------------------------------------------------------------------

bool InOutPutManager::uploadToGpu(const InstanceCpuBuffer& instances)
{
    assert(isValid());
    
    const VkDeviceSize instanceSize = instances.size() * sizeof(InstanceCpuBuffer::value_type);

    if (instanceSize != mGpuStagingInstances.size) return false;
    
    
    std::memcpy(mGpuStagingInstances.mappedMemory, instances.data(), instanceSize);

    auto factory = mEngine->bufferFactory();

    assert(factory != nullptr);

    uint32_t instanceFamilies[2] =
    {
        mEngine->graphicsQueueFamilyIndex(),
        mEngine->computeQueueFamilyIndex()
    };

    return factory->copyBuffer
    (
        mGpuStagingInstances.buffer, 
        mGpuInstances.buffer, 
        instanceSize, 
        VK_PIPELINE_STAGE_HOST_BIT, 
        VK_ACCESS_HOST_WRITE_BIT, 
        VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 
        VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT, 
        mEngine->graphicsQueue(),
        mEngine->graphicsQueueFamilyIndex()
    );
}
//----------------------------------------------------------------------------------------------------------------------

bool InOutPutManager::buildStagingBuffer(uint32_t nInstances)
{
    assert(mEngine != nullptr);

    auto factory = mEngine->bufferFactory();

    assert(factory != nullptr);

    const VkDeviceSize instanceSize = VkDeviceSize(nInstances * sizeof(InstanceCpuBuffer::value_type));
    InstanceCpuBuffer tmp(nInstances);

    return factory->createBuffer
    (
        instanceSize,
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &mGpuStagingInstances,
        tmp.data(),
        instanceSize
    );
}
//----------------------------------------------------------------------------------------------------------------------

bool InOutPutManager::buildGpuBuffer(uint32_t nInstances)
{
    assert(mEngine != nullptr);

    auto factory = mEngine->bufferFactory();

    assert(factory != nullptr);

    const VkDeviceSize instanceSize = VkDeviceSize(nInstances * sizeof(InstanceCpuBuffer::value_type));

    uint32_t instanceFamilies[2] =
    {
        mEngine->graphicsQueueFamilyIndex(),
        mEngine->computeQueueFamilyIndex()
    };

    uint32_t instanceFamilyCount = 0;

    if (mEngine->hasComputeQueue() && instanceFamilies[0] != instanceFamilies[1])
    {
        instanceFamilyCount = 2;
    }

    return factory->createBuffer
    (
        instanceSize,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
        &mGpuInstances,
        nullptr,
        0,
        instanceFamilies,
        instanceFamilyCount
    );
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------