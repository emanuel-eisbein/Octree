#include "VulkanEngine.h"

#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/BufferFactory.h"
#include "Gpu/Rendering/VulkanRenderer.h"
#include "Gpu/Rendering/RenderObject.h"

#include <cstdio>
#include <memory>

using namespace Gpu;

VulkanEngine::VulkanEngine
(
    VkDevice              device, 
    VkPhysicalDevice      physicalDevice,
    VkCommandPool         commandPool,
    VkQueue               queue,
    VkRenderPass          renderPass,
    VkSampleCountFlagBits sampleCountFlagBits,
    const std::string&    renderShaderDir
)
: mDevice(device)
, mPhysicalDevice(physicalDevice)
, mCommandPool(commandPool)
, mQueue(queue)
, mRenderPass(renderPass)
, mSampleCountFlagBits(sampleCountFlagBits)
, mRenderShaderDir(renderShaderDir)
{
    mIsvalid =  (mDevice         != VK_NULL_HANDLE) &&
                (mPhysicalDevice != VK_NULL_HANDLE) &&
                (mCommandPool    != VK_NULL_HANDLE) &&
                (mQueue          != VK_NULL_HANDLE);

    if (!isValid()) 
    {
        fprintf(stderr, "Could not create a valid vulkanEngine!\n");
        reset();
        return;
    }

    mPipelineFactory = std::make_unique<Pipeline::PipelineFactory>(mDevice);
    if (!mPipelineFactory->isValid()) 
    {
        fprintf(stderr, "Could not create a valid PipelineFactory!\n");

        mPipelineFactory.reset(nullptr);
        reset();
        return;
    }

    mBufferFactory = std::make_unique<BufferFactory>(mDevice, mPhysicalDevice, this);
    if (!mBufferFactory->isValid()) 
    {
        fprintf(stderr, "Could not create a valid PipelineFactory!\n");

        mBufferFactory.reset(nullptr);
        mPipelineFactory.reset(nullptr);
        reset();
        return;
    }
}
//----------------------------------------------------------------------------------------------------------------------

VulkanEngine::~VulkanEngine()
{
    if(mBufferFactory != nullptr)
    {
        mBufferFactory.reset(nullptr);
    }

    if(mPipelineFactory != nullptr)
    {
        mPipelineFactory.reset(nullptr);
    }

    reset();
}
//----------------------------------------------------------------------------------------------------------------------

VulkanEngine::RenderObjectPtr VulkanEngine::createRenderObject
(
    Mesh::MeshTyp meshType, 
    VertexFormat vertexType, 
    const char* texturePath
)
{
    if(!isValid()) return nullptr;

    return std::make_unique<RenderObject>(this, meshType, vertexType, texturePath);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanEngine::reset()
{
    mQueue          = VK_NULL_HANDLE;
    mCommandPool    = VK_NULL_HANDLE;
    mPhysicalDevice = VK_NULL_HANDLE;
    mDevice         = VK_NULL_HANDLE;
    mIsvalid        = false;
}
//----------------------------------------------------------------------------------------------------------------------