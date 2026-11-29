#include "BufferFactory.h"
#include "Gpu/VulkanEngine.h"

#include <cstdio>
#include <vulkan/vulkan_core.h>
#include <optional>
#include <cstring>

namespace 
{
// Liefert den Index eines passenden Speichertyps oder std::nullopt,
// wenn typeBits keinen Typ mit den gewuenschten Flags enthaelt.
std::optional<uint32_t> findMemoryType
(
    uint32_t typeBits, 
    VkMemoryPropertyFlags required,
    VkMemoryPropertyFlags forbidden,
    VkPhysicalDeviceMemoryProperties memoryProperties
)
{
    // typeBits sagt, welche Speichertypen für diese Ressource überhaupt in
    // Frage kommen. Daraus nehmen wir den ersten, der alle gewünschten
    // Property-Flags hat und keines der unerwünschten.
    for (uint32_t i = 0; i < memoryProperties.memoryTypeCount; ++i)
    {
        const VkMemoryPropertyFlags flags = memoryProperties.memoryTypes[i].propertyFlags;
        if 
        (
            (typeBits & (1u << i)) != 0
            && (flags & required)  == required
            && (flags & forbidden) == 0
        )
        {
            return i;
        }
    }

    // Kein stiller Fallback auf Index 0: Der waere nicht zwangslaeufig in
    // typeBits enthalten und damit unzulaessig. std::nullopt zwingt den
    // Aufrufer, den Fehler zu behandeln (der Compiler laesst die direkte
    // Zuweisung an einen uint32_t nicht zu).
    return std::nullopt;
}
//----------------------------------------------------------------------------------------------------------------------

bool queryMemoryProperties(VkPhysicalDevice physicalDevice, VkPhysicalDeviceMemoryProperties* memoryProperties)
{
    if (physicalDevice == VK_NULL_HANDLE || memoryProperties == nullptr) return false;

    // Das Physical Device kommt vom Fenster (QVulkanWindow::physicalDevice()).
    // Eine eigene Enumeration waere hier nicht nur unnoetig, sondern falsch:
    // Sie liefert nur Geraete der Instance, nicht das tatsaechlich benutzte.
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, memoryProperties);
    return true;
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace ---------------------------------------------------------------------------------------------------------

using namespace Gpu;

BufferFactory::BufferFactory(VkDevice device, VkPhysicalDevice physicalDevice, VulkanEngine* engine) noexcept
: mDevice(device)
, mEngine(engine)
{
    mIsValid =  (mDevice != VK_NULL_HANDLE) && 
                queryMemoryProperties(physicalDevice, &mMemoryProperties) &&
                (mEngine != nullptr && mEngine->isValid());
}
//----------------------------------------------------------------------------------------------------------------------

BufferFactory::~BufferFactory()
{
    // Kein Aufraeumen noetig: Die Factory besitzt keine Vulkan-Objekte. Die
    // Buffer gehoeren dem Aufrufer (destroyBuffer()).
    mDevice   = VK_NULL_HANDLE;
    mIsValid  = false;
    mEngine   = nullptr;
}
//----------------------------------------------------------------------------------------------------------------------

bool BufferFactory::createBuffer
(
    VkDeviceSize size, 
    VkBufferUsageFlags usage,
    VkMemoryPropertyFlags memoryProperties, 
    Buffer* out,
    const void* data, 
    VkDeviceSize dataSize,
    const uint32_t* queueFamilyIndices,
    uint32_t queueFamilyIndexCount
){
    if (!isValid() || out == nullptr) return false;

    // Immer mit leeren Handles beginnen. Sonst wuerde ein bereits belegter
    // Buffer ueberschrieben und seine Ressourcen waeren nicht mehr erreichbar.
    *out = {};

    // Ein Buffer der Groesse 0 ist laut Spezifikation unzulaessig.
    if (size == 0)
    {
        fprintf(stderr, "createBuffer: size must not be 0\n");
        return false;
    }

    out->size = size;

    // Gibt alle Teile frei, die bis zu einem Fehler entstanden sind, und
    // leert out. Wird an jeder Fehlerstelle unten benutzt.
    auto release = [this](Buffer* buffer)
    {   
        if (buffer->buffer != VK_NULL_HANDLE)
        {
            vkDestroyBuffer(mDevice, buffer->buffer, nullptr);
        }

        if (buffer->mappedMemory != nullptr) 
        {
            vkUnmapMemory(mDevice, buffer->memory);
        }

        if (buffer->memory != VK_NULL_HANDLE)
        {            
            vkFreeMemory(mDevice, buffer->memory, nullptr);
        }

        *buffer = {};
    };

    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    // Buffer, die von mehreren Queue-Familien benutzt werden, laufen im
    // CONCURRENT-Modus. Dann entfaellt der Ownership-Transfer zwischen
    // Compute- und Graphics-Queue. Die Indizes muessen eindeutig sein; der
    // Aufrufer prueft das (gleiche Familie -> EXCLUSIVE benutzen).
    if (queueFamilyIndices != nullptr && queueFamilyIndexCount > 0)
    {
        bufferInfo.sharingMode           = VK_SHARING_MODE_CONCURRENT;
        bufferInfo.queueFamilyIndexCount = queueFamilyIndexCount;
        bufferInfo.pQueueFamilyIndices   = queueFamilyIndices;
    }

    VkResult result = vkCreateBuffer(mDevice, &bufferInfo, nullptr, &out->buffer);
    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "vkCreateBuffer failed: %d\n", int(result));
        release(out);
        return false;
    }

    VkMemoryRequirements requirements = {};
    vkGetBufferMemoryRequirements(mDevice, out->buffer, &requirements);

    // VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD ausschließen: ohne das
    // deviceCoherentMemory-Feature darf so ein Speichertyp nicht verwendet
    // werden. Die Vulkan-Validierung meckert sonst (auf AMD/RADV der Fall).
    const std::optional<uint32_t> memoryIndex = findMemoryType
    (
        requirements.memoryTypeBits,
        memoryProperties,
        VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD,
        mMemoryProperties
    );

    if (!memoryIndex.has_value())
    {
        // Ohne passenden Speichertyp laesst sich der Buffer nicht anlegen.
        // Ein Abbruch mit klarer Meldung ist besser als ein unzulaessiger
        // Index 0, den vkAllocateMemory erst spaeter als Fehler meldet.
        fprintf
        (
            stderr, 
            "No matching memory type (typeBits=0x%x, required=0x%x)\n", 
            requirements.memoryTypeBits, unsigned(memoryProperties)
        );

        // Der VkBuffer existiert bereits - ohne Speicher waere er ein Leck.
        release(out);
        return false;
    }

    VkMemoryAllocateInfo allocateInfo = {};
    allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.allocationSize = requirements.size;
    allocateInfo.memoryTypeIndex = *memoryIndex;

    result = vkAllocateMemory(mDevice, &allocateInfo, nullptr, &out->memory);
    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "vkAllocateMemory failed: %d\n", int(result));
        release(out);
        return false;
    }

    result = vkBindBufferMemory(mDevice, out->buffer, out->memory, 0);
    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "vkBindBufferMemory failed: %d\n", int(result));
        release(out);
        return false;
    }

    // Nur host-sichtbarer Speicher laesst sich mappen. Fuer DEVICE_LOCAL
    // (VRAM) bleibt data deshalb nullptr - die Daten kommen dort per
    // copyBuffer() aus einem Staging-Buffer.
    if (data != nullptr)
    {
        // dataSize muss zur angeforderten Buffergroesse passen; mehr Bytes
        // liessen sich gar nicht in den Buffer schreiben.
        if (dataSize != size)
        {
            fprintf
            (
                stderr, 
                "createBuffer: invalid dataSize %llu for buffer size %llu\n",
                (unsigned long long)dataSize, (unsigned long long)size
            );
            release(out);
            return false;
        }

        //void* mapped = nullptr;
        result = vkMapMemory(mDevice, out->memory, 0, dataSize, 0, &out->mappedMemory);
        if (result != VK_SUCCESS || out->mappedMemory == nullptr)
        {
            fprintf(stderr, "vkMapMemory failed: %d\n", int(result));
            release(out);
            return false;
        }

        std::memcpy(out->mappedMemory, data, size_t(dataSize));
    }

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

bool BufferFactory::copyBuffer
(
    VkBuffer               source,
    VkBuffer               destination,
    VkDeviceSize           size,
    VkPipelineStageFlags   srcStageMask,
    VkAccessFlags          srcAccessMask,
    VkPipelineStageFlags   dstStageMask,
    VkAccessFlags          dstAccessMask,
    VkQueue                queue,
    uint32_t               queueFamilyIndex
)
{
    if
    (
        !isValid()
        || source == VK_NULL_HANDLE
        || destination == VK_NULL_HANDLE
        || queue == VK_NULL_HANDLE
        || size == 0
        || srcStageMask == 0
        || dstStageMask == 0
        || queueFamilyIndex == VK_QUEUE_FAMILY_IGNORED
    )
    {
        return false;
    }

    // Der Command-Pool muss zur Familie der Queue gehoeren, auf der submitted
    // wird. Der Pool von QVulkanWindow liegt auf der Graphics-Familie und darf
    // fuer die Compute-Queue nicht benutzt werden, wenn beide Familien
    // unterschiedlich sind. Ein temporaerer Pool ist hier ausreichend: Uploads
    // passieren nur bei der Initialisierung, nicht pro Frame.
    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags            = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    poolInfo.queueFamilyIndex = queueFamilyIndex;

    VkCommandPool commandPool = VK_NULL_HANDLE;

    if (vkCreateCommandPool(mDevice, &poolInfo, nullptr, &commandPool) != VK_SUCCESS)
    {
        fprintf(stderr, "copyBuffer: could not create a command pool for queue family %u\n", queueFamilyIndex);
        return false;
    }

    // Gibt den temporaeren Pool auf allen Pfaden wieder frei.
    auto releasePool = [this, &commandPool]()
    {
        if (commandPool != VK_NULL_HANDLE)
        {
            vkDestroyCommandPool(mDevice, commandPool, nullptr);
            commandPool = VK_NULL_HANDLE;
        }
    };

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool        = commandPool;
    allocInfo.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;

    if (vkAllocateCommandBuffers(mDevice, &allocInfo, &commandBuffer) != VK_SUCCESS)
    {
        releasePool();
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    if (vkBeginCommandBuffer(commandBuffer, &beginInfo) != VK_SUCCESS)
    {
        releasePool();
        return false;
    }

    // 1. Die Quelle fuer den Transfer lesbar machen. Bei einem host-sichtbaren
    //    Staging-Buffer ist das HOST_WRITE -> TRANSFER_READ. Ohne diese Barriere
    //    darf der Transfer die per memcpy geschriebenen Daten nicht lesen,
    //    auch wenn der Speicher host-kohaerent ist.
    VkBufferMemoryBarrier sourceBarrier = {};
    sourceBarrier.sType               = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    sourceBarrier.srcAccessMask       = srcAccessMask;
    sourceBarrier.dstAccessMask       = VK_ACCESS_TRANSFER_READ_BIT;
    sourceBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    sourceBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    sourceBarrier.buffer              = source;
    sourceBarrier.offset              = 0;
    sourceBarrier.size                = size;

    vkCmdPipelineBarrier
    (
        commandBuffer,
        srcStageMask,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        0,
        0,
        nullptr,
        1,
        &sourceBarrier,
        0,
        nullptr
    );

    VkBufferCopy region = {};
    region.size = size;
    vkCmdCopyBuffer(commandBuffer, source, destination, 1, &region);

    // 2. Das Ziel fuer die spaetere Verwendung sichtbar machen. Das Ziel-Stage
    //    kommt vom Aufrufer: VERTEX_INPUT fuer Mesh-Buffer, COMPUTE_SHADER fuer
    //    Storage-Buffer.
    VkBufferMemoryBarrier destinationBarrier = {};
    destinationBarrier.sType               = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    destinationBarrier.srcAccessMask       = VK_ACCESS_TRANSFER_WRITE_BIT;
    destinationBarrier.dstAccessMask       = dstAccessMask;
    destinationBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    destinationBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    destinationBarrier.buffer              = destination;
    destinationBarrier.offset              = 0;
    destinationBarrier.size                = size;

    vkCmdPipelineBarrier
    (
        commandBuffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        dstStageMask,
        0,
        0,
        nullptr,
        1,
        &destinationBarrier,
        0,
        nullptr
    );

    if (vkEndCommandBuffer(commandBuffer) != VK_SUCCESS)
    {
        releasePool();
        return false;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType                = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount   = 1;
    submitInfo.pCommandBuffers      = &commandBuffer;

    VkResult result;

    if(mEngine->graphicsQueue() == queue)
    {
        std::lock_guard<std::mutex> lock(mEngine->graphicsQueueMutex());
        
        result = vkQueueSubmit(queue, 1, &submitInfo, VK_NULL_HANDLE);
        if (result != VK_SUCCESS)
        {
            fprintf(stderr, "copyBuffer: vkQueueSubmit failed: %d\n", int(result));
            releasePool();
            return false;
        }
 
        result = vkQueueWaitIdle(queue);
 
        if (result != VK_SUCCESS)
        {
            fprintf(stderr, "copyBuffer: vkQueueWaitIdle failed: %d\n", int(result));
            releasePool();
            return false;
        }
    }
    else 
    {
        result = vkQueueSubmit(queue, 1, &submitInfo, VK_NULL_HANDLE);
        if (result != VK_SUCCESS)
        {
            fprintf(stderr, "copyBuffer: vkQueueSubmit failed: %d\n", int(result));
            releasePool();
            return false;
        }
 
        result = vkQueueWaitIdle(queue);
 
        if (result != VK_SUCCESS)
        {
            fprintf(stderr, "copyBuffer: vkQueueWaitIdle failed: %d\n", int(result));
            releasePool();
            return false;
        }
    }
    
    // Der Pool gibt den Command-Buffer mit frei.
    releasePool();

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

void BufferFactory::destroyBuffer(Buffer* buffer)
{
    if (buffer == nullptr) return;

    if (buffer->buffer != VK_NULL_HANDLE)
    {
        vkDestroyBuffer(mDevice, buffer->buffer, nullptr);
    }

    if (buffer->mappedMemory != nullptr) 
    {
        vkUnmapMemory(mDevice, buffer->memory);
    }

    if (buffer->memory != VK_NULL_HANDLE)
    {
        vkFreeMemory(mDevice, buffer->memory, nullptr);
    }

    *buffer = {};
}
//----------------------------------------------------------------------------------------------------------------------


