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
    releaseResources();
}
//----------------------------------------------------------------------------------------------------------------------

bool ComputeContext::createResources()
{
    // Es gibt keinen globalen Command-Buffer mehr: jeder Thread legt sich
    // beim ersten begin() einen eigenen Frame an. Hier ist deshalb nur zu
    // pruefen, dass Device und Queue brauchbar sind.
    return mDevice != VK_NULL_HANDLE && mQueue != VK_NULL_HANDLE;
}
//----------------------------------------------------------------------------------------------------------------------

void ComputeContext::releaseResources()
{
    if (mDevice == VK_NULL_HANDLE)
    {
        return;
    }

    std::lock_guard<std::mutex> lock(mFrameMutex);

    for (auto& entry : mFrames)
    {
        if (entry.second != nullptr)
        {
            destroyFrame(*entry.second);
        }
    }

    mFrames.clear();
}
//----------------------------------------------------------------------------------------------------------------------

bool ComputeContext::createFrame(Frame& frame)
{
    // RESET_COMMAND_BUFFER_BIT: Der Command-Buffer wird pro Dispatch
    // zurueckgesetzt und neu aufgenommen, statt Pool und Buffer neu anzulegen.
    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = mQueueFamilyIndex;

    if (vkCreateCommandPool(mDevice, &poolInfo, nullptr, &frame.pool) != VK_SUCCESS)
    {
        fprintf(stderr, "ComputeContext: could not create a command pool for queue family %u\n", mQueueFamilyIndex);
        return false;
    }

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool        = frame.pool;
    allocInfo.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    if (vkAllocateCommandBuffers(mDevice, &allocInfo, &frame.buffer) != VK_SUCCESS)
    {
        fprintf(stderr, "ComputeContext: could not allocate the command buffer\n");
        destroyFrame(frame);
        return false;
    }

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    if (vkCreateFence(mDevice, &fenceInfo, nullptr, &frame.fence) != VK_SUCCESS)
    {
        fprintf(stderr, "ComputeContext: could not create the fence\n");
        destroyFrame(frame);
        return false;
    }

    frame.layout     = VK_NULL_HANDLE;
    frame.pushOffset = 0;
    frame.recording  = false;

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

void ComputeContext::destroyFrame(Frame& frame)
{
    if (mDevice == VK_NULL_HANDLE)
    {
        return;
    }

    // Der Pool gibt den Command-Buffer mit frei. Beides muss weg, solange das
    // Device noch lebt.
    if (frame.fence != VK_NULL_HANDLE)
    {
        vkDestroyFence(mDevice, frame.fence, nullptr);
        frame.fence = VK_NULL_HANDLE;
    }

    if (frame.pool != VK_NULL_HANDLE)
    {
        vkDestroyCommandPool(mDevice, frame.pool, nullptr);
        frame.pool = VK_NULL_HANDLE;
    }

    frame.buffer    = VK_NULL_HANDLE;
    frame.layout     = VK_NULL_HANDLE;
    frame.pushOffset = 0;
    frame.recording  = false;
}
//----------------------------------------------------------------------------------------------------------------------

ComputeContext::Frame* ComputeContext::frameForCurrentThread()
{
    std::lock_guard<std::mutex> lock(mFrameMutex);

    std::unique_ptr<Frame>& entry = mFrames[std::this_thread::get_id()];

    if (entry == nullptr)
    {
        entry = std::make_unique<Frame>();

        if (!createFrame(*entry))
        {
            entry.reset();
            return nullptr;
        }
    }

    return entry.get();
}
//----------------------------------------------------------------------------------------------------------------------

ComputeContext::Frame* ComputeContext::currentFrame()
{
    std::lock_guard<std::mutex> lock(mFrameMutex);

    auto it = mFrames.find(std::this_thread::get_id());

    return (it == mFrames.end()) ? nullptr : it->second.get();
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

    // vkUpdateDescriptorSets darf nicht gleichzeitig aus mehreren Threads
    // laufen, auch wenn die Ziele verschieden sind.
    std::lock_guard<std::mutex> lock(mDescriptorMutex);

    vkUpdateDescriptorSets(mDevice, 1, &write, 0, nullptr);
    return true;
}
//----------------------------------------------------------------------------------------------------------------------

bool ComputeContext::begin()
{
    if (!mIsValid)
    {
        return false;
    }

    Frame* frame = frameForCurrentThread();

    if (frame == nullptr || frame->recording)
    {
        return false;
    }

    // submitAndWait() wartet auf das Fence dieses Frames, deshalb ist der
    // Buffer beim naechsten begin() garantiert nicht mehr in Benutzung.
    if (vkResetCommandBuffer(frame->buffer, 0) != VK_SUCCESS)
    {
        fprintf(stderr, "ComputeContext: could not reset the command buffer\n");
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    if (vkBeginCommandBuffer(frame->buffer, &beginInfo) != VK_SUCCESS)
    {
        fprintf(stderr, "ComputeContext: could not begin the command buffer\n");
        return false;
    }

    frame->layout     = VK_NULL_HANDLE;
    frame->pushOffset = 0;
    frame->recording  = true;

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

void ComputeContext::bind(const Pipeline::ComputePipeline& pipeline)
{
    Frame* frame = currentFrame();

    if (frame == nullptr || !frame->recording || pipeline.pipeline() == VK_NULL_HANDLE)
    {
        return;
    }

    frame->layout     = pipeline.layout();
    frame->pushOffset = 0;

    vkCmdBindPipeline(frame->buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline.pipeline());

    const VkDescriptorSet descriptorSet = pipeline.descriptorSet();

    if (descriptorSet != VK_NULL_HANDLE)
    {
        vkCmdBindDescriptorSets
        (
            frame->buffer,
            VK_PIPELINE_BIND_POINT_COMPUTE,
            frame->layout,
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
    Frame* frame = currentFrame();

    if (frame == nullptr || !frame->recording ||
        frame->layout == VK_NULL_HANDLE || data == nullptr || size == 0)
    {
        return;
    }

    vkCmdPushConstants
    (
        frame->buffer,
        frame->layout,
        VK_SHADER_STAGE_COMPUTE_BIT,
        frame->pushOffset,
        size,
        data
    );

    frame->pushOffset += size;
}
//----------------------------------------------------------------------------------------------------------------------

void ComputeContext::dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ)
{
    Frame* frame = currentFrame();

    if (frame == nullptr || !frame->recording)
    {
        return;
    }

    vkCmdDispatch(frame->buffer, groupCountX, groupCountY, groupCountZ);
}
//----------------------------------------------------------------------------------------------------------------------

void ComputeContext::dispatchIndirect(VkBuffer buffer, VkDeviceSize offset)
{
    Frame* frame = currentFrame();

    if (frame == nullptr || !frame->recording || buffer == VK_NULL_HANDLE)
    {
        return;
    }

    vkCmdDispatchIndirect(frame->buffer, buffer, offset);
}
//----------------------------------------------------------------------------------------------------------------------

void ComputeContext::computeBarrier()
{
    Frame* frame = currentFrame();

    if (frame == nullptr || !frame->recording)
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
        frame->buffer,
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

void ComputeContext::prepareBarrier()
{
    Frame* frame = currentFrame();

    if (frame == nullptr || !frame->recording)
    {
        return;
    }

    // Der vorherige Pass hat die Parameter fuer den naechsten indirekten
    // Dispatch geschrieben. Der DRAW_INDIRECT-Zugriff ist keine Shader-Stage;
    // deshalb braucht er eine eigene Senke. Der naechste Compute-Pass liest
    // ausserdem die Level-Daten, daher ist COMPUTE_SHADER mit enthalten.
    VkMemoryBarrier barrier = {};
    barrier.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier
    (
        frame->buffer,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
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

void ComputeContext::copyBuffer
(
    VkBuffer     source,
    VkBuffer     destination,
    VkDeviceSize size,
    VkDeviceSize sourceOffset,
    VkDeviceSize destinationOffset
)
{
    Frame* frame = currentFrame();

    if (frame == nullptr || !frame->recording || source == VK_NULL_HANDLE ||
        destination == VK_NULL_HANDLE || size == 0)
    {
        return;
    }

    // Quelle wurde ggf. in einem frueheren Submit von einem Compute-Shader
    // geschrieben. Die Barriere deckt wegen der Submission-Reihenfolge auch
    // diesen Submit ab.
    VkMemoryBarrier toTransfer = {};
    toTransfer.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    toTransfer.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    toTransfer.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

    vkCmdPipelineBarrier
    (
        frame->buffer,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        0,
        1,
        &toTransfer,
        0,
        nullptr,
        0,
        nullptr
    );

    VkBufferCopy region = {};
    region.srcOffset = sourceOffset;
    region.dstOffset = destinationOffset;
    region.size      = size;

    vkCmdCopyBuffer(frame->buffer, source, destination, 1, &region);

    // Das Ziel wird anschliessend von Compute gelesen und beschrieben.
    VkMemoryBarrier toCompute = {};
    toCompute.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    toCompute.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    toCompute.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;

    vkCmdPipelineBarrier
    (
        frame->buffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0,
        1,
        &toCompute,
        0,
        nullptr,
        0,
        nullptr
    );
}
//----------------------------------------------------------------------------------------------------------------------

bool ComputeContext::submitAndWait()
{
    Frame* frame = currentFrame();

    if (!mIsValid || frame == nullptr || !frame->recording)
    {
        return false;
    }

    frame->recording = false;

    if (vkEndCommandBuffer(frame->buffer) != VK_SUCCESS)
    {
        fprintf(stderr, "ComputeContext: could not end the command buffer\n");
        return false;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType              = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers    = &frame->buffer;

    VkResult result = VK_SUCCESS;

    // Queue, Fence und Boarding duerfen nur von einem Thread gleichzeitig
    // benutzt werden. Das eigentliche Warten auf das Fence passiert danach
    // ohne Queue-Mutex, damit andere Threads weiter submitten koennen.
    {
        std::lock_guard<std::mutex> lock(mQueueMutex);

        vkResetFences(mDevice, 1, &frame->fence);
        result = vkQueueSubmit(mQueue, 1, &submitInfo, frame->fence);
    }

    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "ComputeContext: could not submit the command buffer: %d\n", int(result));
        return false;
    }

    result = vkWaitForFences(mDevice, 1, &frame->fence, VK_TRUE, UINT64_MAX);

    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "ComputeContext: waiting for the fence failed: %d\n", int(result));
        return false;
    }

    return true;
}
//----------------------------------------------------------------------------------------------------------------------
