#include "VulkanRenderer.h"

#include <QSize>
#include <QVulkanDeviceFunctions>
#include <QVulkanInstance>

#include <cstdint>

namespace {

// Clear-Farbe des Renderers. Sie ist linear (das Default-Swapchain-Format ist
// *_SRGB); Schwarz sieht in linearem und sRGB-Farbraum gleich aus, deshalb darf
// der Widget-Container exakt dieselbe Farbe benutzen - es blitzt nichts auf.
constexpr float kClearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
//----------------------------------------------------------------------------------------------------------------------

struct Vertex
{
    float position[3];
};
//----------------------------------------------------------------------------------------------------------------------

constexpr Vertex kTriangle[] = 
{
    { {  0.0f, -0.5f, 0.0f } },
    { {  0.5f,  0.5f, 0.0f } },
    { { -0.5f,  0.5f, 0.0f } },
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace

using namespace Gpu;

VulkanRenderer::VulkanRenderer(QVulkanWindow* window) : mWindow(window)
{
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::startNextFrame()
{
    const QSize size = mWindow->swapChainImageSize();

    // Qt hat den Command Buffer bereits im Recording-Zustand; submitted und
    // presented wird er, sobald frameReady() aufgerufen wurde.
    VkCommandBuffer commandBuffer = mWindow->currentCommandBuffer();

    // Der Default-Renderpass hat zwei Attachments (Farbe + Depth/Stencil),
    // bei Multisampling drei.
    VkClearValue clearValues[2] = {};
    clearValues[0].color = {{ kClearColor[0], kClearColor[1], kClearColor[2], kClearColor[3] }};
    clearValues[1].depthStencil = { 1.0f, 0 };

    // Informationen für den Beginn des Renderpasses zusammenstellen.
    VkRenderPassBeginInfo beginInfo = {};

    // Typ der Vulkan-Struktur festlegen.
    beginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;

    // Renderpass verwenden, den QVulkanWindow bereitstellt.
    beginInfo.renderPass = mWindow->defaultRenderPass();

    // Framebuffer des aktuell zu bearbeitenden Swapchain-Images abrufen.
    beginInfo.framebuffer = mWindow->currentFramebuffer();

    // Ursprung der Renderfläche (linke obere Ecke).
    beginInfo.renderArea.offset = { 0, 0 };

    // Größe der Renderfläche entsprechend der Swapchain festlegen.
    beginInfo.renderArea.extent = { uint32_t(size.width()), uint32_t(size.height()) };

    // Der Default-Renderpass hat MSAA: Farbe + Resolve + Tiefe = 3 Anhänge,
    // ohne MSAA nur Farbe + Tiefe = 2.

    // Anzahl der übergebenen Clear-Werte.
    // Achtung: Die Anzahl muss zur Anzahl der Attachments passen,
    // für die im Renderpass VK_ATTACHMENT_LOAD_OP_CLEAR verwendet wird.
    beginInfo.clearValueCount = 2;

    // Zeiger auf die zuvor definierten Clear-Werte.
    beginInfo.pClearValues = clearValues;

    // Gerätefunktionen für das verwendete Vulkan-Device abrufen.
    // QVulkanWindow stellt hierfür eine passende Funktionsschnittstelle bereit.
    QVulkanDeviceFunctions* functions = mWindow->vulkanInstance()->deviceFunctions(mWindow->device());

    // Renderpass aufzeichnen.
    // VK_SUBPASS_CONTENTS_INLINE bedeutet, dass die Zeichenbefehle direkt in diesem Command Buffer aufgezeichnet werden.
    functions->vkCmdBeginRenderPass(commandBuffer, &beginInfo, VK_SUBPASS_CONTENTS_INLINE);

    // Renderpass beenden.
    // An dieser Stelle werden noch keine eigenen Geometrien gezeichnet.
    functions->vkCmdEndRenderPass(commandBuffer);

    // Qt mitteilen, dass die Aufzeichnung dieses Frames abgeschlossen ist.
    // QVulkanWindow übernimmt anschließend Submission und Präsentation.
    mWindow->frameReady();
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::initResources()
{
    mDevice = mWindow->device();
    mDeviceFunctions = mWindow->vulkanInstance()->deviceFunctions(mDevice);

    queryMemoryProperties();
    createVertexBuffer();
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::releaseResources()
{
    if (mDeviceFunctions && mDevice != VK_NULL_HANDLE)
    {
        destroyBuffer(&mVertexBuffer);
    }

    mVertexBuffer    = {};
    mDeviceFunctions = nullptr;
    mDevice          = VK_NULL_HANDLE;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::queryMemoryProperties()
{
    if (mMemoryPropertiesQueried) return;

    // QVulkanWindow gibt das verwendete VkPhysicalDevice nicht heraus. Wir
    // holen es uns deshalb direkt von der Instance. Standardmäßig nimmt
    // QVulkanWindow das erste Gerät (siehe setPhysicalDeviceIndex()).
    QVulkanInstance* instance = mWindow->vulkanInstance();
    QVulkanFunctions* instanceFunctions = instance->functions();

    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    uint32_t deviceCount = 0;
    if 
    (
        instanceFunctions->vkEnumeratePhysicalDevices
        (
            instance->vkInstance(), 
            &deviceCount, 
            nullptr
        ) == VK_SUCCESS
        && deviceCount > 0
    )
    {
        std::vector<VkPhysicalDevice> devices(deviceCount);
        if (instanceFunctions->vkEnumeratePhysicalDevices(instance->vkInstance(), &deviceCount, devices.data()) == VK_SUCCESS)
            physicalDevice = devices.front();
    }

    if (physicalDevice != VK_NULL_HANDLE)
    {
        instanceFunctions->vkGetPhysicalDeviceMemoryProperties(physicalDevice, &mMemoryProperties);
    }    
    else
    {
        qWarning("No physical device found");
    }
        
    mMemoryPropertiesQueried = true;
}
//----------------------------------------------------------------------------------------------------------------------

uint32_t VulkanRenderer::findMemoryType
(
    uint32_t typeBits, 
    VkMemoryPropertyFlags required,
    VkMemoryPropertyFlags forbidden
)
{
    // typeBits sagt, welche Speichertypen für diese Ressource überhaupt in
    // Frage kommen. Daraus nehmen wir den ersten, der alle gewünschten
    // Property-Flags hat und keines der unerwünschten.
    for (uint32_t i = 0; i < mMemoryProperties.memoryTypeCount; ++i)
    {
        const VkMemoryPropertyFlags flags = mMemoryProperties.memoryTypes[i].propertyFlags;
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

    qWarning("No useable storege typ found (typeBits=0x%x)", typeBits);

    return 0;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::createBuffer
(
    VkDeviceSize size, 
    VkBufferUsageFlags usage,
    VkMemoryPropertyFlags memoryProperties, 
    Buffer* out,
    const void* data, VkDeviceSize dataSize
){
    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    mDeviceFunctions->vkCreateBuffer(mDevice, &bufferInfo, nullptr, &out->buffer);

    VkMemoryRequirements requirements = {};
    mDeviceFunctions->vkGetBufferMemoryRequirements(mDevice, out->buffer, &requirements);

    // VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD ausschließen: ohne das
    // deviceCoherentMemory-Feature darf so ein Speichertyp nicht verwendet
    // werden. Die Vulkan-Validierung meckert sonst (auf AMD/RADV der Fall).
    const uint32_t memoryIndex = findMemoryType(requirements.memoryTypeBits, memoryProperties,
                                                VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD);

    VkMemoryAllocateInfo allocateInfo = {};
    allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.allocationSize = requirements.size;
    allocateInfo.memoryTypeIndex = memoryIndex;
    mDeviceFunctions->vkAllocateMemory(mDevice, &allocateInfo, nullptr, &out->memory);
    mDeviceFunctions->vkBindBufferMemory(mDevice, out->buffer, out->memory, 0);

    if (data != nullptr)
    {
        void* mapped = nullptr;

        mDeviceFunctions->vkMapMemory(mDevice, out->memory, 0, dataSize, 0, &mapped);
        std::memcpy(mapped, data, size_t(dataSize));
        mDeviceFunctions->vkUnmapMemory(mDevice, out->memory);
    }
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::copyBuffer(VkBuffer source, VkBuffer destination, VkDeviceSize size)
{
    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = mWindow->graphicsCommandPool();
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    mDeviceFunctions->vkAllocateCommandBuffers(mDevice, &allocInfo, &commandBuffer);

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    mDeviceFunctions->vkBeginCommandBuffer(commandBuffer, &beginInfo);

    VkBufferCopy region = {};
    region.size = size;
    mDeviceFunctions->vkCmdCopyBuffer(commandBuffer, source, destination, 1, &region);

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
    mDeviceFunctions->vkCmdPipelineBarrier(commandBuffer,
                                            VK_PIPELINE_STAGE_TRANSFER_BIT,
                                            VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                                            0, 0, nullptr, 1, &barrier, 0, nullptr);

    mDeviceFunctions->vkEndCommandBuffer(commandBuffer);

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    mDeviceFunctions->vkQueueSubmit(mWindow->graphicsQueue(), 1, &submitInfo, VK_NULL_HANDLE);
    mDeviceFunctions->vkQueueWaitIdle(mWindow->graphicsQueue());

    mDeviceFunctions->vkFreeCommandBuffers(mDevice, mWindow->graphicsCommandPool(), 1, &commandBuffer);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::destroyBuffer(Buffer* buffer)
{
    if (buffer->buffer != VK_NULL_HANDLE)
    {
        mDeviceFunctions->vkDestroyBuffer(mDevice, buffer->buffer, nullptr);
    }

    if (buffer->memory != VK_NULL_HANDLE)
    {
        mDeviceFunctions->vkFreeMemory(mDevice, buffer->memory, nullptr);
    }

    *buffer = {};
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::createVertexBuffer()
{
    // 1. Staging-Buffer: host-sichtbar, nur als Zwischenstation.
    Buffer staging;

    createBuffer
    (
        sizeof(kTriangle), 
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &staging, 
        kTriangle, 
        sizeof(kTriangle)
    );

    // 2. Ziel: schneller Device-Speicher (VRAM).
    mVertexBuffer = {};
    createBuffer
    (
        sizeof(kTriangle),
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 
        &mVertexBuffer
    );

    // 3. Kopieren und Staging wieder freigeben.
    copyBuffer(staging.buffer, mVertexBuffer.buffer, sizeof(kTriangle));
    destroyBuffer(&staging);
}
//----------------------------------------------------------------------------------------------------------------------