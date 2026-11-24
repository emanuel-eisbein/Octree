#include "Simulatior.h"

#include "Gpu/BufferFactory.h"
#include "Gpu/Pipeline/ComputePipeline.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/VulkanEngine.h"

#include <chrono>
#include <cstdio>
#include <vector>

using namespace Simulation;
using namespace Gpu;

namespace {

constexpr VkDeviceSize kInputBytes  = Simulatior::kElementCount * sizeof(float);
constexpr VkDeviceSize kOutputBytes = Simulatior::kGroupCount   * sizeof(float);
//----------------------------------------------------------------------------------------------------------------------

// Erwartete Summe der Testdaten 1..kElementCount.
constexpr float expectedSum()
{
    return float(Simulatior::kElementCount) * float(Simulatior::kElementCount + 1) / 2.0f;
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace ---------------------------------------------------------------------------------------------------------

Simulatior::Simulatior(Parameter* param, VulkanEngine* engine)
    : mParameter(param)
    , mEngine(engine)
{
    init();
}
//----------------------------------------------------------------------------------------------------------------------

Simulatior::~Simulatior()
{
    // Erst den Worker anhalten; danach greift niemand mehr auf die Handles zu.
    stop();
    cleanup();
}
//----------------------------------------------------------------------------------------------------------------------

void Simulatior::start()
{
    if (!mIsValid || mStarted || mParameter == nullptr)
    {
        return;
    }

    mParameter->isRunning.store(true, std::memory_order_release);
    mStarted = true;
    mThread  = std::thread(&Simulatior::run, this);
}
//----------------------------------------------------------------------------------------------------------------------

void Simulatior::stop()
{
    if (mParameter != nullptr)
    {
        mParameter->isRunning.store(false, std::memory_order_release);
    }

    if (mThread.joinable())
    {
        mThread.join();
    }

    mStarted = false;
}
//----------------------------------------------------------------------------------------------------------------------

void Simulatior::init()
{
    if (mEngine == nullptr || !mEngine->isValid() || mEngine->pipelineFactory() == nullptr)
    {
        fprintf(stderr, "Simulator: no valid VulkanEngine\n");
        return;
    }

    if (!mEngine->hasComputeQueue())
    {
        fprintf(stderr, "Simulator: engine has no separate compute queue\n");
        return;
    }

    VkDevice device = mEngine->device();

    // Descriptor-Set-Layout: Binding 0 liest die Eingabewerte, Binding 1
    // schreibt eine Teil-Summe pro Workgroup. Beides sind Storage-Buffer, die
    // nur im Compute-Shader benutzt werden.
    VkDescriptorSetLayoutBinding bindings[2] = {};

    bindings[0].binding         = 0;
    bindings[0].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags      = VK_SHADER_STAGE_COMPUTE_BIT;

    bindings[1].binding         = 1;
    bindings[1].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags      = VK_SHADER_STAGE_COMPUTE_BIT;

    VkDescriptorSetLayoutCreateInfo setLayoutInfo = {};
    setLayoutInfo.sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    setLayoutInfo.bindingCount = 2;
    setLayoutInfo.pBindings    = bindings;

    if (vkCreateDescriptorSetLayout(device, &setLayoutInfo, nullptr, &mSetLayout) != VK_SUCCESS)
    {
        fprintf(stderr, "Simulator: could not create the descriptor set layout\n");
        return;
    }

    // Layout und Pipeline kommen aus der vorhandenen PipelineFactory. Die
    // Factory besitzt die Handles und gibt sie ueber den ComputePipeline-
    // Destruktor wieder frei; sie muss also vor der Engine zerstoert werden.
    mPipeline = mEngine->pipelineFactory()->createComputePipeline
    (
        mEngine->renderShaderDir() + "sum.comp.spv",
        &mSetLayout,
        1,
        0
    );

    if (mPipeline == nullptr)
    {
        fprintf(stderr, "Simulator: could not create the compute pipeline\n");
        return;
    }

    // Eigener Command-Pool auf der Compute-Familie: Der Pool von
    // QVulkanWindow gehoert dem GUI-Thread und darf nicht parallel aus dem
    // Simulation-Thread benutzt werden.
    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = mEngine->computeQueueFamilyIndex();

    if (vkCreateCommandPool(device, &poolInfo, nullptr, &mCommandPool) != VK_SUCCESS)
    {
        fprintf(stderr, "Simulator: could not create the command pool\n");
        return;
    }

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool        = mCommandPool;
    allocInfo.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    if (vkAllocateCommandBuffers(device, &allocInfo, &mCommandBuffer) != VK_SUCCESS)
    {
        fprintf(stderr, "Simulator: could not allocate the command buffer\n");
        return;
    }

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;

    if (vkCreateFence(device, &fenceInfo, nullptr, &mFence) != VK_SUCCESS)
    {
        fprintf(stderr, "Simulator: could not create the fence\n");
        return;
    }

    // Testdaten 1..1024. Host-sichtbar und host-kohaerent, damit weder ein
    // Staging-Buffer noch ein explizites Invalidieren noetig ist.
    std::vector<float> values(kElementCount);

    for (uint32_t i = 0; i < kElementCount; ++i)
    {
        values[i] = float(i + 1);
    }

    const VkMemoryPropertyFlags memoryFlags =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    auto* buffers = mEngine->bufferFactory();

    if (!buffers->createBuffer
        (
            kInputBytes,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            memoryFlags,
            &mInput,
            values.data(),
            kInputBytes
        ))
    {
        fprintf(stderr, "Simulator: could not create the input buffer\n");
        return;
    }

    if (!buffers->createBuffer
        (
            kOutputBytes,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            memoryFlags,
            &mOutput
        ))
    {
        fprintf(stderr, "Simulator: could not create the output buffer\n");
        return;
    }

    // Deskriptor-Pool und Set fuer die beiden Storage-Buffer.
    VkDescriptorPoolSize poolSize = {};
    poolSize.type            = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSize.descriptorCount = 2;

    VkDescriptorPoolCreateInfo descriptorPoolInfo = {};
    descriptorPoolInfo.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    descriptorPoolInfo.maxSets       = 1;
    descriptorPoolInfo.poolSizeCount = 1;
    descriptorPoolInfo.pPoolSizes    = &poolSize;

    if (vkCreateDescriptorPool(device, &descriptorPoolInfo, nullptr, &mDescriptorPool) != VK_SUCCESS)
    {
        fprintf(stderr, "Simulator: could not create the descriptor pool\n");
        return;
    }

    VkDescriptorSetAllocateInfo descriptorAllocInfo = {};
    descriptorAllocInfo.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    descriptorAllocInfo.descriptorPool     = mDescriptorPool;
    descriptorAllocInfo.descriptorSetCount = 1;
    descriptorAllocInfo.pSetLayouts        = &mSetLayout;

    if (vkAllocateDescriptorSets(device, &descriptorAllocInfo, &mDescriptorSet) != VK_SUCCESS)
    {
        fprintf(stderr, "Simulator: could not allocate the descriptor set\n");
        return;
    }

    VkDescriptorBufferInfo inputInfo  = {};
    inputInfo.buffer = mInput.buffer;
    inputInfo.offset = 0;
    inputInfo.range  = kInputBytes;

    VkDescriptorBufferInfo outputInfo = {};
    outputInfo.buffer = mOutput.buffer;
    outputInfo.offset = 0;
    outputInfo.range  = kOutputBytes;

    VkWriteDescriptorSet writes[2] = {};

    writes[0].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet          = mDescriptorSet;
    writes[0].dstBinding      = 0;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writes[0].pBufferInfo     = &inputInfo;

    writes[1].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet          = mDescriptorSet;
    writes[1].dstBinding      = 1;
    writes[1].descriptorCount = 1;
    writes[1].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writes[1].pBufferInfo     = &outputInfo;

    vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);

    mIsValid = true;
}
//----------------------------------------------------------------------------------------------------------------------

void Simulatior::cleanup()
{
    // Ist die Engine schon weg, duerfen die Handles nicht mehr angefasst
    // werden. Die Pipeline gehoert der Factory und wird deshalb nur dann
    // regulaer zerstoert, wenn die Engine noch lebt.
    if (mEngine != nullptr && mEngine->isValid())
    {
        VkDevice device = mEngine->device();
        auto* buffers   = mEngine->bufferFactory();

        if (mDescriptorPool != VK_NULL_HANDLE)
        {
            vkDestroyDescriptorPool(device, mDescriptorPool, nullptr);
            mDescriptorPool = VK_NULL_HANDLE;
            mDescriptorSet  = VK_NULL_HANDLE;
        }

        if (mFence != VK_NULL_HANDLE)
        {
            vkDestroyFence(device, mFence, nullptr);
            mFence = VK_NULL_HANDLE;
        }

        // Der Command-Pool gibt den Command-Buffer mit frei.
        if (mCommandPool != VK_NULL_HANDLE)
        {
            vkDestroyCommandPool(device, mCommandPool, nullptr);
            mCommandPool    = VK_NULL_HANDLE;
            mCommandBuffer  = VK_NULL_HANDLE;
        }

        if (buffers != nullptr)
        {
            buffers->destroyBuffer(&mInput);
            buffers->destroyBuffer(&mOutput);
        }

        if (mSetLayout != VK_NULL_HANDLE)
        {
            vkDestroyDescriptorSetLayout(device, mSetLayout, nullptr);
            mSetLayout = VK_NULL_HANDLE;
        }
    }

    mPipeline.reset(nullptr);
    mIsValid = false;
}
//----------------------------------------------------------------------------------------------------------------------

void Simulatior::sum()
{
    if (!mIsValid || mEngine == nullptr || !mEngine->isValid() || mPipeline == nullptr)
    {
        return;
    }

    if (!mEngine->hasComputeQueue())
    {
        return;
    }

    VkDevice device = mEngine->device();
    VkQueue  queue  = mEngine->computeQueue();

    if (vkResetCommandBuffer(mCommandBuffer, 0) != VK_SUCCESS)
    {
        return;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    if (vkBeginCommandBuffer(mCommandBuffer, &beginInfo) != VK_SUCCESS)
    {
        return;
    }

    // Die Eingabewerte wurden vom Host geschrieben. Der Compute-Shader darf sie
    // erst nach einer HOST_WRITE -> SHADER_READ-Abhaengigkeit lesen.
    VkBufferMemoryBarrier inputBarrier = {};
    inputBarrier.sType               = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    inputBarrier.srcAccessMask       = VK_ACCESS_HOST_WRITE_BIT;
    inputBarrier.dstAccessMask       = VK_ACCESS_SHADER_READ_BIT;
    inputBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    inputBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    inputBarrier.buffer              = mInput.buffer;
    inputBarrier.offset              = 0;
    inputBarrier.size                = kInputBytes;

    vkCmdPipelineBarrier
    (
        mCommandBuffer,
        VK_PIPELINE_STAGE_HOST_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        0,
        0,
        nullptr,
        1,
        &inputBarrier,
        0,
        nullptr
    );

    vkCmdBindPipeline(mCommandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, mPipeline->pipeline());
    vkCmdBindDescriptorSets
    (
        mCommandBuffer,
        VK_PIPELINE_BIND_POINT_COMPUTE,
        mPipeline->layout(),
        0,
        1,
        &mDescriptorSet,
        0,
        nullptr
    );

    vkCmdDispatch(mCommandBuffer, kGroupCount, 1, 1);

    // Teil-Summen fuer den Host sichtbar machen.
    VkBufferMemoryBarrier outputBarrier = {};
    outputBarrier.sType               = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    outputBarrier.srcAccessMask       = VK_ACCESS_SHADER_WRITE_BIT;
    outputBarrier.dstAccessMask       = VK_ACCESS_HOST_READ_BIT;
    outputBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    outputBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    outputBarrier.buffer              = mOutput.buffer;
    outputBarrier.offset              = 0;
    outputBarrier.size                = kOutputBytes;

    vkCmdPipelineBarrier
    (
        mCommandBuffer,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_HOST_BIT,
        0,
        0,
        nullptr,
        1,
        &outputBarrier,
        0,
        nullptr
    );

    if (vkEndCommandBuffer(mCommandBuffer) != VK_SUCCESS)
    {
        return;
    }

    vkResetFences(device, 1, &mFence);

    VkSubmitInfo submitInfo = {};
    submitInfo.sType                = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount   = 1;
    submitInfo.pCommandBuffers      = &mCommandBuffer;

    if (vkQueueSubmit(queue, 1, &submitInfo, mFence) != VK_SUCCESS)
    {
        fprintf(stderr, "Simulator: vkQueueSubmit failed\n");
        return;
    }

    if (vkWaitForFences(device, 1, &mFence, VK_TRUE, UINT64_MAX) != VK_SUCCESS)
    {
        fprintf(stderr, "Simulator: vkWaitForFences failed\n");
        return;
    }

    // Ergebnis auslesen: Der Speicher ist host-kohaerent, deshalb genuegt
    // map/unmap ohne zusaetzliches Invalidieren.
    void* mapped = nullptr;

    if (vkMapMemory(device, mOutput.memory, 0, kOutputBytes, 0, &mapped) != VK_SUCCESS
        || mapped == nullptr)
    {
        fprintf(stderr, "Simulator: could not map the output buffer\n");
        return;
    }

    const float* partials = static_cast<const float*>(mapped);
    float total           = 0.0f;

    for (uint32_t i = 0; i < kGroupCount; ++i)
    {
        total += partials[i];
    }

    vkUnmapMemory(device, mOutput.memory);

    mResult = total;

    // Nur ausgeben, wenn sich das Ergebnis geaendert hat; sonst wuerde der
    // Thread bei 10 Durchlaeufen pro Sekunde das Log fluten.
    if (!mHasResult || total != mLastLogged)
    {
        printf
        (
            "Simulation: compute sum = %.1f (expected %.1f)\n",
            double(total),
            double(expectedSum())
        );

        mLastLogged = total;
        mHasResult  = true;
    }
}
//----------------------------------------------------------------------------------------------------------------------

void Simulatior::run()
{
    while (mParameter != nullptr && mParameter->isRunning.load(std::memory_order_acquire))
    {
        sum();

        // In kleinen Schritten schlafen, damit stop() zuegig reagiert.
        for (uint32_t slept = 0; slept < kSleepMillis; slept += 10)
        {
            if (mParameter == nullptr || !mParameter->isRunning.load(std::memory_order_acquire))
            {
                break;
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
}
//----------------------------------------------------------------------------------------------------------------------
