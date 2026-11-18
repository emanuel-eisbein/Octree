#include "BufferFactory.h"

#include <cassert>
#include <cstdio>
#include <vulkan/vulkan_core.h>
#include <optional>
#include <cstring>
#include <vector>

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
){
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

bool queryMemoryProperties(VkInstance instance, VkPhysicalDeviceMemoryProperties* memoryProperties)
{
    // Zwei Aufrufe: der erste liefert nur die Anzahl, der zweite die Handles.
    // Das ist das übliche Muster für Vulkan-Enumerationen.
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    uint32_t deviceCount = 0;
    if 
    (
        vkEnumeratePhysicalDevices
        (
            instance, 
            &deviceCount, 
            nullptr
        ) != VK_SUCCESS
    )
    {
        return false;
    }
    
    std::vector<VkPhysicalDevice> devices(deviceCount);
    if 
    (
        vkEnumeratePhysicalDevices
        (
            instance, 
            &deviceCount, 
            devices.data()
        ) != VK_SUCCESS
    )
    {
        return false;
    }
    
    physicalDevice = devices.front();
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, memoryProperties);

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace ---------------------------------------------------------------------------------------------------------

using namespace Gpu;

BufferFactory::BufferFactory(VkInstance instance, VkDevice device) noexcept: mInstance(instance), mDevice(device)
{
    mIsValid = queryMemoryProperties(mInstance, &mMemoryProperties);
}
//----------------------------------------------------------------------------------------------------------------------

BufferFactory::~BufferFactory()
{
    mDevice   = VK_NULL_HANDLE;
    mInstance = VK_NULL_HANDLE;
    mIsValid  = false;
}
//----------------------------------------------------------------------------------------------------------------------

bool BufferFactory::createBuffer
(
    VkDeviceSize size, 
    VkBufferUsageFlags usage,
    VkMemoryPropertyFlags memoryProperties, 
    Buffer* out,
    const void* data, 
    VkDeviceSize dataSize
){
    if (!isValid()) return false;

    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    vkCreateBuffer(mDevice, &bufferInfo, nullptr, &out->buffer);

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
            "No matching memory type (typeBits=0x%x, required=0x%x)", 
            requirements.memoryTypeBits, unsigned(memoryProperties)
        );
        
        return false;
    }

    VkMemoryAllocateInfo allocateInfo = {};
    allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.allocationSize = requirements.size;
    allocateInfo.memoryTypeIndex = *memoryIndex;
    vkAllocateMemory(mDevice, &allocateInfo, nullptr, &out->memory);
    vkBindBufferMemory(mDevice, out->buffer, out->memory, 0);

    // Nur host-sichtbarer Speicher laesst sich mappen. Fuer DEVICE_LOCAL
    // (VRAM) bleibt data deshalb nullptr - die Daten kommen dort per
    // copyBuffer() aus einem Staging-Buffer.
    if (data != nullptr)
    {
        void* mapped = nullptr;

        vkMapMemory(mDevice, out->memory, 0, dataSize, 0, &mapped);
        std::memcpy(mapped, data, size_t(dataSize));
        vkUnmapMemory(mDevice, out->memory);
    }

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

bool BufferFactory::copyBuffer
(
    VkBuffer source, 
    VkBuffer destination, 
    VkDeviceSize size, 
    VkCommandPool commandPool,
    VkQueue queue
)
{
    if (!isValid() || commandPool == VK_NULL_HANDLE) return false;

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    if
    (
        vkAllocateCommandBuffers
        (
            mDevice, 
            &allocInfo, 
            &commandBuffer
        ) != VK_SUCCESS
    )
    {
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(commandBuffer, &beginInfo);

    VkBufferCopy region = {};
    region.size = size;
    vkCmdCopyBuffer(commandBuffer, source, destination, 1, &region);

    // Kopie -> Vertex-Fetch: Verfügbarkeit + Sichtbarkeit sicherstellen.
    VkBufferMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.buffer = destination;
    barrier.offset = 0;
    barrier.size = size;
    vkCmdPipelineBarrier
    (
        commandBuffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
        0,
        0,
        nullptr,
        1,
        &barrier,
        0,
        nullptr
    );

    vkEndCommandBuffer(commandBuffer);

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    vkQueueSubmit(queue, 1, &submitInfo, VK_NULL_HANDLE);
    vkQueueWaitIdle(queue);

    vkFreeCommandBuffers
    (
        mDevice,
        commandPool,
        1,
        &commandBuffer
    );

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

void BufferFactory::destroyBuffer(Buffer* buffer)
{
    if (buffer != nullptr) return;

    if (buffer->buffer != VK_NULL_HANDLE)
    {
        vkDestroyBuffer(mDevice, buffer->buffer, nullptr);
    }

    if (buffer->memory != VK_NULL_HANDLE)
    {
        vkFreeMemory(mDevice, buffer->memory, nullptr);
    }

    *buffer = {};
}
//----------------------------------------------------------------------------------------------------------------------


