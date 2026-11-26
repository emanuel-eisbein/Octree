#include "Simulator.h"
#include "Simulation/Inizialiser.h"
#include "Simulation/Structures.h"
#include "Gpu/BufferFactory.h"
#include "Gpu/Pipeline/ComputePipeline.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/VulkanEngine.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <exception>
#include <thread>
#include <vulkan/vulkan_core.h>

using namespace Simulation;
using namespace Gpu;

namespace {

// Legt einen kurzlebigen Command-Pool auf der angegebenen Queue-Familie an.
// Der Pool von QVulkanWindow gehoert zur Graphics-Familie und darf fuer die
// Compute-Queue nicht benutzt werden, wenn beide Familien getrennt sind.
VkCommandPool createTransientPool(VkDevice device, uint32_t queueFamilyIndex)
{
    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags            = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    poolInfo.queueFamilyIndex = queueFamilyIndex;

    VkCommandPool pool = VK_NULL_HANDLE;

    if (vkCreateCommandPool(device, &poolInfo, nullptr, &pool) != VK_SUCCESS)
    {
        fprintf(stderr, "Simulator: could not create a command pool for queue family %u\n", queueFamilyIndex);
        return VK_NULL_HANDLE;
    }

    return pool;
}

} // namespace ---------------------------------------------------------------------------------------------------------

Simulator::Simulator(Parameter* param, VulkanEngine* engine, const Gpu::Buffer& outputBuffer)
    : mParameter(param)
    , mEngine(engine)
    , mOutput(outputBuffer)
{
    // Die Publish-Pipeline wird hier auf dem aufrufenden (GUI-)Thread angelegt,
    // nicht im Worker. Der Descriptor-Set wird erst in puplishOutPut() mit den
    // tatsaechlichen Buffern beschrieben, weil mAtoms erst nach der
    // Initialisierung existiert.
    if (!createPublishPipeline())
    {
        fprintf(stderr, "Simulator: publish pipeline is not available\n");
    }
}
//----------------------------------------------------------------------------------------------------------------------

Simulator::~Simulator()
{
    // Erst den Worker anhalten; danach greift niemand mehr auf die Handles zu.
    stop();

    // Nur mAtoms gehoert dem Simulator. mOutput gehoert der Scene und wird
    // dort freigegeben.
    mEngine->bufferFactory()->destroyBuffer(&mAtoms);

    // Die Pipeline muss vor der Engine zerstoert werden. Der unique_ptr macht
    // das automatisch; die Factory lebt zu diesem Zeitpunkt noch, weil
    // VulkanWindow die Simulation vor der Engine freigibt.
}
//----------------------------------------------------------------------------------------------------------------------

bool Simulator::createPublishPipeline()
{
    // Set 0, Binding 0 = Atome (Storage, nur lesen)
    // Set 0, Binding 1 = Output/Instanzen (Storage, nur schreiben)
    VkDescriptorSetLayoutBinding bindings[2] = {};

    bindings[0].binding         = 0;
    bindings[0].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags      = VK_SHADER_STAGE_COMPUTE_BIT;

    bindings[1].binding         = 1;
    bindings[1].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags      = VK_SHADER_STAGE_COMPUTE_BIT;

    mPublishPipeline = mEngine->pipelineFactory()->createComputePipeline
    (
        mEngine->renderShaderDir() + "publish.comp.spv",
        bindings,
        2,
        sizeof(Math::vec3) + sizeof(uint32_t)
    );

    return mPublishPipeline != nullptr;
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::start()
{
    // Nicht zweimal starten: mThread.joinable() bleibt true, bis stop()
    // gejoint hat. Ohne diese Pruefung wuerde die Zuweisung an einen bereits
    // laufenden std::thread std::terminate ausloesen.
    if (mParameter == nullptr || mThread.joinable())
    {
        return;
    }

    // hier warten bis wert geschrieben wurde
    mParameter->isRunning.store(true, std::memory_order_release);
    mThread  = std::thread(&Simulator::run, this);
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::stop()
{
    if (mParameter != nullptr)
    {
        // hier wareten bis wert geschrieben wurde
        mParameter->isRunning.store(false, std::memory_order_release);
    }

    if (mThread.joinable())
    {
        mThread.join();
    }
}
//----------------------------------------------------------------------------------------------------------------------

uint32_t Simulator::outputCount() const
{
    return mAtomCount;
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::run()
{
    // hier wirklich warten bis der wert gelesen wurde
    bool isRunning = mParameter->isRunning.load(std::memory_order_acquire);
    bool isInitzialsed = mParameter->isInitzialsed.load(std::memory_order_relaxed);

    if (!isInitzialsed)
    {
        Initializer initer(mParameter, mEngine);

        // Buffer-Erzeugung kann fehlschlagen (kein Speichertyp, Vulkan-Fehler).
        // Eine Exception darf den Thread nicht verlassen, sonst beendet
        // std::terminate das ganze Programm.
        try
        {
            initer.genNormalDistribution();
            mAtoms     = initer.createAtomsBuffer();
            mAtomCount = mParameter->nAtoms.load(std::memory_order_relaxed);
        }
        catch (const std::exception& error)
        {
            fprintf(stderr, "Simulator: initialization failed: %s\n", error.what());
            mParameter->isRunning.store(false, std::memory_order_release);
            return;
        }

        // Atome -> Output auf der GPU kopieren. Der Output-Buffer ist damit
        // als Instanz-Buffer fuer den Renderer bereit.
        if (!puplishOutPut())
        {
            mParameter->isRunning.store(false, std::memory_order_release);
            return;
        }

        mParameter->isInitzialsed.store(true, std::memory_order_release);

        initer.sortAtoms();
    }

    while (isRunning)
    {
        printf("I'm working!\n");

        // to simulate havy work
        std::this_thread::sleep_for(std::chrono::seconds(1));

        // hier nicht blockierend lesen, wenn gerade geschrieben wird weiter machen und beim nächsten mal lesen
        isRunning = mParameter->isRunning.load(std::memory_order_relaxed);
    }
}
//----------------------------------------------------------------------------------------------------------------------

bool Simulator::puplishOutPut()
{
    auto box = mParameter->box.load(std::memory_order_relaxed);
    // fuer instanz rendering kopieren
    // mAtoms -> mOutput
    if (mEngine == nullptr || !mEngine->isValid() || !mEngine->hasComputeQueue())
    {
        fprintf(stderr, "Simulator: no compute queue for publishing\n");
        return false;
    }

    if (mPublishPipeline == nullptr)
    {
        fprintf(stderr, "Simulator: no publish pipeline\n");
        return false;
    }

    if (mAtoms.buffer == VK_NULL_HANDLE || mOutput.buffer == VK_NULL_HANDLE || mAtomCount == 0)
    {
        fprintf(stderr, "Simulator: atom or output buffer is missing\n");
        return false;
    }

    VkDevice device = mEngine->device();

    // Descriptor-Set mit den aktuellen Buffern verbinden.
    VkDescriptorBufferInfo atomInfo = {};
    atomInfo.buffer = mAtoms.buffer;
    atomInfo.offset = 0;
    atomInfo.range  = VK_WHOLE_SIZE;

    VkDescriptorBufferInfo outputInfo = {};
    outputInfo.buffer = mOutput.buffer;
    outputInfo.offset = 0;
    outputInfo.range  = VK_WHOLE_SIZE;

    VkWriteDescriptorSet writes[2] = {};

    writes[0].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet          = mPublishPipeline->descriptorSet();
    writes[0].dstBinding      = 0;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writes[0].pBufferInfo     = &atomInfo;

    writes[1].sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet          = mPublishPipeline->descriptorSet();
    writes[1].dstBinding      = 1;
    writes[1].descriptorCount = 1;
    writes[1].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writes[1].pBufferInfo     = &outputInfo;

    vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);

    // Command-Pool und -Buffer auf der Compute-Familie.
    VkCommandPool pool = createTransientPool(device, mEngine->computeQueueFamilyIndex());

    if (pool == VK_NULL_HANDLE)
    {
        return false;
    }

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool        = pool;
    allocInfo.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;

    if (vkAllocateCommandBuffers(device, &allocInfo, &commandBuffer) != VK_SUCCESS)
    {
        fprintf(stderr, "Simulator: could not allocate the publish command buffer\n");
        vkDestroyCommandPool(device, pool, nullptr);
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    if (vkBeginCommandBuffer(commandBuffer, &beginInfo) != VK_SUCCESS)
    {
        vkDestroyCommandPool(device, pool, nullptr);
        return false;
    }

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, mPublishPipeline->pipeline());

    VkDescriptorSet descriptorSet = mPublishPipeline->descriptorSet();

    vkCmdBindDescriptorSets
    (
        commandBuffer,
        VK_PIPELINE_BIND_POINT_COMPUTE,
        mPublishPipeline->layout(),
        0,
        1,
        &descriptorSet,
        0,
        nullptr
    );

    // Box zuerst (Offset 0), count direkt dahinter (Offset 12). Durch die
    // Reihenfolge im Shader passt das 16-Byte-Alignment ohne Padding-Struct.
    vkCmdPushConstants
    (
        commandBuffer,
        mPublishPipeline->layout(),
        VK_SHADER_STAGE_COMPUTE_BIT,
        0,
        sizeof(box),
        &box
    );

    vkCmdPushConstants
    (
        commandBuffer,
        mPublishPipeline->layout(),
        VK_SHADER_STAGE_COMPUTE_BIT,
        sizeof(box),
        sizeof(mAtomCount),
        &mAtomCount
    );

    const uint32_t groupCount = (mAtomCount + kLocalSize - 1) / kLocalSize;
    vkCmdDispatch(commandBuffer, groupCount, 1, 1);

    // Keine Barrier hier: Die reine Compute-Familie unterstuetzt die
    // VERTEX_INPUT-Stage nicht. Der Host wartet unten per vkQueueWaitIdle;
    // die Sichtbarmachung fuer den Vertex-Input passiert im Renderer auf der
    // Graphics-Queue (siehe VulkanRenderer::startNextFrame).
    if (vkEndCommandBuffer(commandBuffer) != VK_SUCCESS)
    {
        vkDestroyCommandPool(device, pool, nullptr);
        return false;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType              = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers    = &commandBuffer;

    VkResult result = vkQueueSubmit(mEngine->computeQueue(), 1, &submitInfo, VK_NULL_HANDLE);

    if (result == VK_SUCCESS)
    {
        result = vkQueueWaitIdle(mEngine->computeQueue());
    }

    // Der Pool gibt den Command-Buffer mit frei.
    vkDestroyCommandPool(device, pool, nullptr);

    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "Simulator: publishing failed: %d\n", int(result));
        return false;
    }

    printf("Simulator: published %u atom instances to the GPU\n", mAtomCount);
    return true;
}
//----------------------------------------------------------------------------------------------------------------------
