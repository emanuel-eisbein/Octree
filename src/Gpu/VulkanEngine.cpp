#include "VulkanEngine.h"

#include "Gpu/ComputeContext.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/BufferFactory.h"
#include "Graphics/RenderObject.h"

#include <cstdio>
#include <memory>
#include <vulkan/vulkan_core.h>

namespace Gpu {

VulkanEngine::VulkanEngine
(
    VkDevice              device, 
    VkPhysicalDevice      physicalDevice,
    VkCommandPool         commandPool,
    VkQueue               graphicsQueue,
    uint32_t              graphicsQueueFamilyIndex,
    VkQueue               computeQueue,
    uint32_t              computeQueueFamilyIndex,
    VkRenderPass          renderPass,
    VkSampleCountFlagBits sampleCountFlagBits,
    const std::string&    renderShaderDir
)
: mDevice(device)
, mPhysicalDevice(physicalDevice)
, mCommandPool(commandPool)
, mGraphicsQueue(graphicsQueue)
, mGraphicsQueueFamilyIndex(graphicsQueueFamilyIndex)
, mComputeQueue(computeQueue)
, mComputeQueueFamilyIndex(computeQueueFamilyIndex)
, mRenderPass(renderPass)
, mSampleCountFlagBits(sampleCountFlagBits)
, mRenderShaderDir(renderShaderDir)
{
    mIsvalid =  (mDevice         != VK_NULL_HANDLE) &&
                (mPhysicalDevice != VK_NULL_HANDLE) &&
                (mCommandPool    != VK_NULL_HANDLE) &&
                (mGraphicsQueue  != VK_NULL_HANDLE);

    if (!isValid()) 
    {
        fprintf(stderr, "Could not create a valid vulkanEngine!\n");
        reset();
        return;
    }

    // Compute-Ressourcen (Pool, Command-Buffer, Fence) liegen gebuendelt im
    // ComputeContext. Die Queue selbst bleibt Eigentum des Devices.
    if (mComputeQueue != VK_NULL_HANDLE)
    {
        mComputeContext = std::make_unique<ComputeContext>
        (
            mDevice,
            mComputeQueue,
            mComputeQueueFamilyIndex
        );

        if (!mComputeContext->isValid())
        {
            fprintf(stderr, "VulkanEngine: compute context is not available\n");
            mComputeContext.reset(nullptr);
        }
    }

    mPipelineFactory = std::make_unique<Pipeline::PipelineFactory>(this);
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

    if (!createTextureSetLayout())
    {
        fprintf(stderr, "Could not create a valid VkDescriptorSetLayout!\n");
        mBufferFactory.reset(nullptr);
        mPipelineFactory.reset(nullptr);
        reset();
        return;
    }

    if (!createLightSetLayout())
    {
        fprintf(stderr, "Could not create the light descriptor set layout!\n");
        mBufferFactory.reset(nullptr);
        mPipelineFactory.reset(nullptr);
        reset();
        return;
    }
}
//----------------------------------------------------------------------------------------------------------------------

VulkanEngine::~VulkanEngine()
{
    // Der Context besitzt Pool, Command-Buffer und Fence und muss freigegeben
    // werden, solange das Device noch lebt.
    mComputeContext.reset(nullptr);

    if(mBufferFactory != nullptr)
    {
        mBufferFactory.reset(nullptr);
    }

    if(mPipelineFactory != nullptr)
    {
        mPipelineFactory.reset(nullptr);
    }

    if (mTextureSetLayout != VK_NULL_HANDLE)
    {
        vkDestroyDescriptorSetLayout(
        mDevice,
        mTextureSetLayout,
        nullptr
        );

        mTextureSetLayout = VK_NULL_HANDLE;
    }

    if (mLightSetLayout != VK_NULL_HANDLE)
    {
        vkDestroyDescriptorSetLayout(
        mDevice,
        mLightSetLayout,
        nullptr
        );

        mLightSetLayout = VK_NULL_HANDLE;
    }

    reset();
}
//----------------------------------------------------------------------------------------------------------------------

VulkanEngine::RenderObjectPtr VulkanEngine::createRenderObject(const RenderObjectDescr& descriptor) const
{
    if(!isValid()) return nullptr;

    return std::make_unique<VulkanEngine::RenderObject>(this, descriptor);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanEngine::reset()
{
    mGraphicsQueue  = VK_NULL_HANDLE;
    mCommandPool    = VK_NULL_HANDLE;
    mPhysicalDevice = VK_NULL_HANDLE;
    mDevice         = VK_NULL_HANDLE;
    mIsvalid        = false;
}
//----------------------------------------------------------------------------------------------------------------------

bool VulkanEngine::createTextureSetLayout() noexcept
{
    VkDescriptorSetLayoutBinding binding{};
    binding.binding = 0;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    info.bindingCount = 1;
    info.pBindings = &binding;

    VkResult result = vkCreateDescriptorSetLayout(
        mDevice,
        &info,
        nullptr,
        &mTextureSetLayout
    );

    return result == VK_SUCCESS;
}
//----------------------------------------------------------------------------------------------------------------------

bool VulkanEngine::createLightSetLayout() noexcept
{
    // Die Lichtparameter liegen in einem host-sichtbaren, gemappten
    // Storage-Buffer. Der Fragment-Shader liest ihn; ein Set reicht, weil der
    // Buffer pro Frame aktualisiert wird.
    VkDescriptorSetLayoutBinding binding{};
    binding.binding         = 0;
    binding.descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    binding.descriptorCount = 1;
    binding.stageFlags      = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_VERTEX_BIT;

    VkDescriptorSetLayoutCreateInfo info{};
    info.sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    info.bindingCount = 1;
    info.pBindings    = &binding;

    VkResult result = vkCreateDescriptorSetLayout(
        mDevice,
        &info,
        nullptr,
        &mLightSetLayout
    );

    return result == VK_SUCCESS;
}
//----------------------------------------------------------------------------------------------------------------------

}