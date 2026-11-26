#include "ComputeContext.h"

#include "Gpu/Pipeline/ComputePipeline.h"

#include <cstdio>

using namespace Gpu;

ComputeContext::ComputeContext(VkDevice device, VkQueue queue, uint32_t queueFamilyIndex)
    : mDevice(device)
    , mQueue(queue)
    , mQueueFamilyIndex(queueFamilyIndex)
{
    if (mDevice == VK_NULL_HANDLE || mQueue == VK_NULL_HANDLE)
    {
        fprintf(stderr, "ComputeContext: device or queue is missing\n");
        return;
    }

    mIsValid = createResources();

    if (!mIsValid)
    {
        fprintf(stderr, "ComputeContext: could not create compute resources\n");
    }
}
//----------------------------------------------------------------------------------------------------------------------

ComputeContext::~ComputeContext()
{
    if (mDevice == VK_NULL_HANDLE)
    {
        return;
    }

    // Der Pool gibt den Command-Buffer mit frei. Beides muss weg, solange das
    // Device noch lebt.
    if (mFence != VK_NULL_HANDLE)
    {
        vkDestroyFence(mDevice, mFence, nullptr);
        mFence = VK_NULL_HANDLE;
    }

    if (mCommandPool != VK_NULL_HANDLE)
    {
        vkDestroyCommandPool(mDevice, mCommandPool, nullptr);
        mCommandPool = VK_NULL_HANDLE;
    }

    mCommandBuffer = VK_NULL_HANDLE;
}
//----------------------------------------------------------------------------------------------------------------------

bool ComputeContext::createResources()
{
    // RESET_COMMAND_BUFFER_BIT: Der Command-Buffer wird pro Dispatch
    // zurueckgesetzt und neu aufgenommen, statt Pool und Buffer neu anzulegen.
    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = mQueueFamilyIndex;

    if (vkCreateCommandPool(mDevice, &poolInfo, nullptr, &mCommandPool) != VK_SUCCESS)
    {
        fprintf(stderr, "ComputeContext: could not create a command pool for queue family %u\n", mQueueFamilyIndex);
        return false;
    }

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool        = mCommandPool;
    allocInfo.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    if (vkAllocateCommandBuffers(mDevice, &allocInfo, &mCommandBuffer) != VK_SUCCESS)
    {
        fprintf(stderr, "ComputeContext: could not allocate the command buffer\n");
        return false;
    }

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    if (vkCreateFence(mDevice, &fenceInfo, nullptr, &mFence) != VK_SUCCESS)
    {
        fprintf(stderr, "ComputeContext: could not create the fence\n");
        return false;
    }

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

bool ComputeContext::setStorageBuffer
(
    const Pipeline::ComputePipeline& pipeline,
    uint32_t                         binding,
    VkBuffer                         buffer
)
{
    if (!mIsValid || buffer == VK_NULL_HANDLE || pipeline.descriptorSet() == VK_NULL_HANDLE)
    {
        return false;
    }

    VkDescriptorBufferInfo bufferInfo = {};
    bufferInfo.buffer = buffer;
    bufferInfo.offset = 0;
    bufferInfo.range  = VK_WHOLE_SIZE;

    VkWriteDescriptorSet write = {};
    write.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet          = pipeline.descriptorSet();
    write.dstBinding      = binding;
    write.descriptorCount = 1;
    write.descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    write.pBufferInfo     = &bufferInfo;

    vkUpdateDescriptorSets(mDevice, 1, &write, 0, nullptr);
    return true;
}
//----------------------------------------------------------------------------------------------------------------------

bool ComputeContext::begin()
{
    if (!mIsValid || mIsRecording)
    {
        return false;
    }

    // submitAndWait() wartet auf den Fence, deshalb ist der Buffer beim
    // naechsten begin() garantiert nicht mehr in Benutzung.
    if (vkResetCommandBuffer(mCommandBuffer, 0) != VK_SUCCESS)
    {
        fprintf(stderr, "ComputeContext: could not reset the command buffer\n");
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    if (vkBeginCommandBuffer(mCommandBuffer, &beginInfo) != VK_SUCCESS)
    {
        fprintf(stderr, "ComputeContext: could not begin the command buffer\n");
        return false;
    }

    mPipelineLayout = VK_NULL_HANDLE;
    mPushOffset     = 0;
    mIsRecording    = true;

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

void ComputeContext::bind(const Pipeline::ComputePipeline& pipeline)
{
    if (!mIsRecording || pipeline.pipeline() == VK_NULL_HANDLE)
    {
        return;
    }

    mPipelineLayout = pipeline.layout();
    mPushOffset     = 0;

    vkCmdBindPipeline(mCommandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline.pipeline());

    const VkDescriptorSet descriptorSet = pipeline.descriptorSet();

    if (descriptorSet != VK_NULL_HANDLE)
    {
        vkCmdBindDescriptorSets
        (
            mCommandBuffer,
            VK_PIPELINE_BIND_POINT_COMPUTE,
            mPipelineLayout,
            0,
            1,
            &descriptorSet,
            0,
            nullptr
        );
    }
}
//----------------------------------------------------------------------------------------------------------------------

void ComputeContext::push(const void* data, uint32_t size)
{
    if (!mIsRecording || mPipelineLayout == VK_NULL_HANDLE || data == nullptr || size == 0)
    {
        return;
    }

    vkCmdPushConstants
    (
        mCommandBuffer,
        mPipelineLayout,
        VK_SHADER_STAGE_COMPUTE_BIT,
        mPushOffset,
        size,
        data
    );

    mPushOffset += size;
}
//----------------------------------------------------------------------------------------------------------------------

void ComputeContext::dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ)
{
    if (!mIsRecording)
    {
        return;
    }

    vkCmdDispatch(mCommandBuffer, groupCountX, groupCountY, groupCountZ);
}
//----------------------------------------------------------------------------------------------------------------------

void ComputeContext::computeBarrier()
{
    if (!mIsRecording)
    {
        return;
    }

    // Globale Speicherbarriere innerhalb der Compute-Stage. Sie deckt alle
    // Storage-Buffer ab, die in diesem Command-Buffer beschrieben wurden.
    VkMemoryBarrier barrier = {};
    barrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;

    vkCmdPipelineBarrier
    (
        mCommandBuffer,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0,
        1,
        &barrier,
        0,
        nullptr,
        0,
        nullptr
    );
}
//----------------------------------------------------------------------------------------------------------------------

bool ComputeContext::submitAndWait()
{
    if (!mIsValid || !mIsRecording)
    {
        return false;
    }

    mIsRecording = false;

    if (vkEndCommandBuffer(mCommandBuffer) != VK_SUCCESS)
    {
        fprintf(stderr, "ComputeContext: could not end the command buffer\n");
        return false;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType              = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers    = &mCommandBuffer;

    vkResetFences(mDevice, 1, &mFence);

    VkResult result = vkQueueSubmit(mQueue, 1, &submitInfo, mFence);

    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "ComputeContext: could not submit the command buffer: %d\n", int(result));
        return false;
    }

    result = vkWaitForFences(mDevice, 1, &mFence, VK_TRUE, UINT64_MAX);

    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "ComputeContext: waiting for the fence failed: %d\n", int(result));
        return false;
    }

    return true;
}
//----------------------------------------------------------------------------------------------------------------------
