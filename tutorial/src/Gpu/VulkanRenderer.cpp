#include "VulkanRenderer.h"

#include <QColor>
#include <QFile>
#include <QSize>
#include <QVulkanDeviceFunctions>
#include <QVulkanFunctions>
#include <QVulkanInstance>

#include <cstring>
#include <iterator>
#include <vector>

namespace {

// Ein Vertex: Position in Clip-Space und Texturkoordinate.
struct Vertex
{
    float position[3];
    float texCoord[2];
};

constexpr Vertex kQuad[] = {
    { { -0.7f, -0.7f, 0.0f }, { 0.0f, 1.0f } },
    { {  0.7f, -0.7f, 0.0f }, { 1.0f, 1.0f } },
    { {  0.7f,  0.7f, 0.0f }, { 1.0f, 0.0f } },
    { { -0.7f,  0.7f, 0.0f }, { 0.0f, 0.0f } },
};

// Ein Quad aus zwei Dreiecken: 0-1-2 und 0-2-3.
constexpr uint16_t kIndices[] = { 0, 1, 2, 0, 2, 3 };

// Clear-Farbe in linearem Farbraum (Default-Swapchain ist *_SRGB).
// Das sind die linearen Werte zu sRGB #292A30 (siehe GpuView-Hintergrund).
constexpr float kClearColor[4] = { 0.f, 0.f, 0.f, 1.0f };

} // namespace

using namespace Gpu;

VulkanRenderer::VulkanRenderer(QVulkanWindow* window) : m_window(window)
{
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::initResources()
{
    m_device = m_window->device();
    m_deviceFunctions = m_window->vulkanInstance()->deviceFunctions(m_device);

    queryMemoryProperties();
    createVertexBuffer();
    createIndexBuffer();
    createTexture();
    createDescriptorSet();
    createPipeline();
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::releaseResources()
{
    if (m_deviceFunctions && m_device != VK_NULL_HANDLE)
    {
        if (m_pipeline != VK_NULL_HANDLE)
            m_deviceFunctions->vkDestroyPipeline(m_device, m_pipeline, nullptr);
        if (m_pipelineLayout != VK_NULL_HANDLE)
            m_deviceFunctions->vkDestroyPipelineLayout(m_device, m_pipelineLayout, nullptr);

        if (m_descriptorPool != VK_NULL_HANDLE)
            m_deviceFunctions->vkDestroyDescriptorPool(m_device, m_descriptorPool, nullptr);
        if (m_descriptorSetLayout != VK_NULL_HANDLE)
            m_deviceFunctions->vkDestroyDescriptorSetLayout(m_device, m_descriptorSetLayout, nullptr);

        if (m_sampler != VK_NULL_HANDLE)
            m_deviceFunctions->vkDestroySampler(m_device, m_sampler, nullptr);
        if (m_textureView != VK_NULL_HANDLE)
            m_deviceFunctions->vkDestroyImageView(m_device, m_textureView, nullptr);
        if (m_textureImage != VK_NULL_HANDLE)
            m_deviceFunctions->vkDestroyImage(m_device, m_textureImage, nullptr);
        if (m_textureMemory != VK_NULL_HANDLE)
            m_deviceFunctions->vkFreeMemory(m_device, m_textureMemory, nullptr);

        destroyBuffer(&m_vertexBuffer);
        destroyBuffer(&m_indexBuffer);
    }

    m_pipeline = VK_NULL_HANDLE;
    m_pipelineLayout = VK_NULL_HANDLE;
    m_descriptorPool = VK_NULL_HANDLE;
    m_descriptorSetLayout = VK_NULL_HANDLE;
    m_descriptorSet = VK_NULL_HANDLE;
    m_sampler = VK_NULL_HANDLE;
    m_textureView = VK_NULL_HANDLE;
    m_textureImage = VK_NULL_HANDLE;
    m_textureMemory = VK_NULL_HANDLE;
    m_vertexBuffer = {};
    m_indexBuffer = {};
    m_deviceFunctions = nullptr;
    m_device = VK_NULL_HANDLE;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::startNextFrame()
{
    const QSize size = m_window->swapChainImageSize();
    VkCommandBuffer commandBuffer = m_window->currentCommandBuffer();

    VkClearValue clearValues[2] = {};
    clearValues[0].color = {{ kClearColor[0], kClearColor[1], kClearColor[2], kClearColor[3] }};
    clearValues[1].depthStencil = { 1.0f, 0 };

    VkRenderPassBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    beginInfo.renderPass = m_window->defaultRenderPass();
    beginInfo.framebuffer = m_window->currentFramebuffer();
    beginInfo.renderArea.extent = { uint32_t(size.width()), uint32_t(size.height()) };
    beginInfo.clearValueCount = m_window->sampleCountFlagBits() > VK_SAMPLE_COUNT_1_BIT ? 3 : 2;
    beginInfo.pClearValues = clearValues;

    m_deviceFunctions->vkCmdBeginRenderPass(commandBuffer, &beginInfo, VK_SUBPASS_CONTENTS_INLINE);

    m_deviceFunctions->vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline);

    // Viewport/Scissor sind dynamisch: passt sich jedem Resize ohne
    // Pipeline-Neuaufbau an.
    VkViewport viewport = { 0.0f, 0.0f, float(size.width()), float(size.height()), 0.0f, 1.0f };
    VkRect2D scissor = { { 0, 0 }, { uint32_t(size.width()), uint32_t(size.height()) } };
    m_deviceFunctions->vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
    m_deviceFunctions->vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

    VkDeviceSize offset = 0;
    const VkBuffer vertexBuffer = m_vertexBuffer.buffer;
    m_deviceFunctions->vkCmdBindVertexBuffers(commandBuffer, 0, 1, &vertexBuffer, &offset);
    m_deviceFunctions->vkCmdBindIndexBuffer(commandBuffer, m_indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT16);
    m_deviceFunctions->vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                               m_pipelineLayout, 0, 1, &m_descriptorSet, 0, nullptr);
    m_deviceFunctions->vkCmdDrawIndexed(commandBuffer, uint32_t(std::size(kIndices)), 1, 0, 0, 0);

    m_deviceFunctions->vkCmdEndRenderPass(commandBuffer);

    m_window->frameReady();
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::createVertexBuffer()
{
    // 1. Staging-Buffer: host-sichtbar, nur als Zwischenstation.
    Buffer staging;
    createBuffer(sizeof(kQuad), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                 &staging, kQuad, sizeof(kQuad));

    // 2. Ziel: schneller Device-Speicher (VRAM).
    m_vertexBuffer = {};
    createBuffer(sizeof(kQuad),
                 VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &m_vertexBuffer);

    // 3. Kopieren und Staging wieder freigeben.
    copyBuffer(staging.buffer, m_vertexBuffer.buffer, sizeof(kQuad));
    destroyBuffer(&staging);
}

void VulkanRenderer::copyBuffer(VkBuffer source, VkBuffer destination, VkDeviceSize size)
{
    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = m_window->graphicsCommandPool();
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    m_deviceFunctions->vkAllocateCommandBuffers(m_device, &allocInfo, &commandBuffer);

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    m_deviceFunctions->vkBeginCommandBuffer(commandBuffer, &beginInfo);

    VkBufferCopy region = {};
    region.size = size;
    m_deviceFunctions->vkCmdCopyBuffer(commandBuffer, source, destination, 1, &region);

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
    m_deviceFunctions->vkCmdPipelineBarrier(commandBuffer,
                                            VK_PIPELINE_STAGE_TRANSFER_BIT,
                                            VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                                            0, 0, nullptr, 1, &barrier, 0, nullptr);

    m_deviceFunctions->vkEndCommandBuffer(commandBuffer);

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    m_deviceFunctions->vkQueueSubmit(m_window->graphicsQueue(), 1, &submitInfo, VK_NULL_HANDLE);
    m_deviceFunctions->vkQueueWaitIdle(m_window->graphicsQueue());

    m_deviceFunctions->vkFreeCommandBuffers(m_device, m_window->graphicsCommandPool(), 1, &commandBuffer);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::createIndexBuffer()
{
    m_indexBuffer = {};
    createBuffer(sizeof(kIndices), VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                 &m_indexBuffer, kIndices, sizeof(kIndices));
}
//----------------------------------------------------------------------------------------------------------------------

QImage VulkanRenderer::createCheckerboardImage()
{
    // 64x64 Pixel, 8x8 Pixel große Felder: das Schachbrett macht sichtbar,
    // ob Texturkoordinaten und Filterung stimmen.
    constexpr int kSize = 64;
    constexpr int kCell = 8;

    QImage image(kSize, kSize, QImage::Format_RGBA8888);
    for (int y = 0; y < kSize; ++y)
    {
        for (int x = 0; x < kSize; ++x)
        {
            const bool even = ((x / kCell) + (y / kCell)) % 2 == 0;
            image.setPixelColor(x, y, even ? QColor(0xB6, 0xF0, 0xE4) : QColor(0x3A, 0x8C, 0x7A));
        }
    }
    return image;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::createTexture()
{
    const QImage image = createCheckerboardImage();
    const uint32_t width = uint32_t(image.width());
    const uint32_t height = uint32_t(image.height());
    const VkDeviceSize imageSize = VkDeviceSize(image.sizeInBytes());

    // 1. Staging-Buffer: host-sichtbar, damit die Bilddaten hineinkopiert
    //    werden können.
    Buffer staging;
    createBuffer(imageSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                 &staging, image.constBits(), imageSize);

    // 2. Das eigentliche Bild: bleibt im schnellen Device-Speicher.
    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = VK_FORMAT_R8G8B8A8_SRGB; // sRGB: Sampling liefert lineare Werte
    imageInfo.extent = { width, height, 1 };
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    m_deviceFunctions->vkCreateImage(m_device, &imageInfo, nullptr, &m_textureImage);

    VkMemoryRequirements requirements = {};
    m_deviceFunctions->vkGetImageMemoryRequirements(m_device, m_textureImage, &requirements);

    const std::optional<uint32_t> memoryIndex = findMemoryType(requirements.memoryTypeBits,
                                                               VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                                                               VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD);
    // Wie bei den Buffern: lieber mit klarer Meldung abbrechen als einen
    // unpassenden Speichertyp zu verwenden. Ohne Textur gaebe es hier nichts
    // zu zeichnen, das spaetere Scheitern waere nur schwerer zu finden.
    if (!memoryIndex.has_value())
        qFatal("No matching memory type for the texture (typeBits=0x%x)", requirements.memoryTypeBits);

    VkMemoryAllocateInfo allocateInfo = {};
    allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.allocationSize = requirements.size;
    allocateInfo.memoryTypeIndex = *memoryIndex;
    m_deviceFunctions->vkAllocateMemory(m_device, &allocateInfo, nullptr, &m_textureMemory);
    m_deviceFunctions->vkBindImageMemory(m_device, m_textureImage, m_textureMemory, 0);

    // 3. Einmaliger Command-Buffer: Layoutwechsel, Kopie, Layoutwechsel.
    VkCommandBufferAllocateInfo commandInfo = {};
    commandInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    commandInfo.commandPool = m_window->graphicsCommandPool();
    commandInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    commandInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    m_deviceFunctions->vkAllocateCommandBuffers(m_device, &commandInfo, &commandBuffer);

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    m_deviceFunctions->vkBeginCommandBuffer(commandBuffer, &beginInfo);

    transitionImageLayout(commandBuffer, m_textureImage,
                          VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

    VkBufferImageCopy region = {};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.imageExtent = { width, height, 1 };
    m_deviceFunctions->vkCmdCopyBufferToImage(commandBuffer, staging.buffer, m_textureImage,
                                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    transitionImageLayout(commandBuffer, m_textureImage,
                          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    m_deviceFunctions->vkEndCommandBuffer(commandBuffer);

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    m_deviceFunctions->vkQueueSubmit(m_window->graphicsQueue(), 1, &submitInfo, VK_NULL_HANDLE);
    m_deviceFunctions->vkQueueWaitIdle(m_window->graphicsQueue());

    m_deviceFunctions->vkFreeCommandBuffers(m_device, m_window->graphicsCommandPool(), 1, &commandBuffer);
    destroyBuffer(&staging);

    // 4. Image-View: beschreibt, wie der Shader auf das Bild zugreift.
    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = m_textureImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = imageInfo.format;
    viewInfo.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    m_deviceFunctions->vkCreateImageView(m_device, &viewInfo, nullptr, &m_textureView);

    // 5. Sampler: lineare Filterung, Wiederholung außerhalb 0..1.
    VkSamplerCreateInfo samplerInfo = {};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.maxAnisotropy = 1.0f;
    m_deviceFunctions->vkCreateSampler(m_device, &samplerInfo, nullptr, &m_sampler);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::transitionImageLayout(VkCommandBuffer commandBuffer, VkImage image,
                                           VkImageLayout oldLayout, VkImageLayout newLayout)
{
    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };

    VkPipelineStageFlags sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    VkPipelineStageFlags destinationStage = VK_PIPELINE_STAGE_TRANSFER_BIT;

    if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED
        && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)
    {
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        destinationStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    }
    else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
             && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
    {
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        sourceStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        destinationStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    }

    m_deviceFunctions->vkCmdPipelineBarrier(commandBuffer, sourceStage, destinationStage, 0,
                                            0, nullptr, 0, nullptr, 1, &barrier);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::createDescriptorSet()
{
    VkDescriptorSetLayoutBinding binding = {};
    binding.binding = 0;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 1;
    layoutInfo.pBindings = &binding;
    m_deviceFunctions->vkCreateDescriptorSetLayout(m_device, &layoutInfo, nullptr, &m_descriptorSetLayout);

    VkDescriptorPoolSize poolSize = {};
    poolSize.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSize.descriptorCount = 1;

    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = 1;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &poolSize;
    m_deviceFunctions->vkCreateDescriptorPool(m_device, &poolInfo, nullptr, &m_descriptorPool);

    VkDescriptorSetAllocateInfo allocateInfo = {};
    allocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocateInfo.descriptorPool = m_descriptorPool;
    allocateInfo.descriptorSetCount = 1;
    allocateInfo.pSetLayouts = &m_descriptorSetLayout;
    m_deviceFunctions->vkAllocateDescriptorSets(m_device, &allocateInfo, &m_descriptorSet);

    VkDescriptorImageInfo imageInfo = {};
    imageInfo.sampler = m_sampler;
    imageInfo.imageView = m_textureView;
    imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkWriteDescriptorSet write = {};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = m_descriptorSet;
    write.dstBinding = 0;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &imageInfo;
    m_deviceFunctions->vkUpdateDescriptorSets(m_device, 1, &write, 0, nullptr);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::queryMemoryProperties()
{
    if (m_memoryPropertiesQueried)
        return;

    // QVulkanWindow gibt das verwendete VkPhysicalDevice nicht heraus. Wir
    // holen es uns deshalb direkt von der Instance. Standardmäßig nimmt
    // QVulkanWindow das erste Gerät (siehe setPhysicalDeviceIndex()).
    QVulkanInstance* instance = m_window->vulkanInstance();
    QVulkanFunctions* instanceFunctions = instance->functions();

    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    uint32_t deviceCount = 0;
    if (instanceFunctions->vkEnumeratePhysicalDevices(instance->vkInstance(), &deviceCount, nullptr) == VK_SUCCESS
        && deviceCount > 0)
    {
        std::vector<VkPhysicalDevice> devices(deviceCount);
        if (instanceFunctions->vkEnumeratePhysicalDevices(instance->vkInstance(), &deviceCount, devices.data()) == VK_SUCCESS)
            physicalDevice = devices.front();
    }

    if (physicalDevice != VK_NULL_HANDLE)
        instanceFunctions->vkGetPhysicalDeviceMemoryProperties(physicalDevice, &m_memoryProperties);
    else
        qWarning("No physical device found - memory types are left empty");

    m_memoryPropertiesQueried = true;
}
//----------------------------------------------------------------------------------------------------------------------

std::optional<uint32_t> VulkanRenderer::findMemoryType(uint32_t typeBits,
                                                      VkMemoryPropertyFlags required,
                                                      VkMemoryPropertyFlags forbidden)
{
    // typeBits sagt, welche Speichertypen für diese Ressource überhaupt in
    // Frage kommen. Daraus nehmen wir den ersten, der alle gewünschten
    // Property-Flags hat und keines der unerwünschten.
    for (uint32_t i = 0; i < m_memoryProperties.memoryTypeCount; ++i)
    {
        const VkMemoryPropertyFlags flags = m_memoryProperties.memoryTypes[i].propertyFlags;
        if ((typeBits & (1u << i)) != 0
            && (flags & required) == required
            && (flags & forbidden) == 0)
            return i;
    }

    // Kein stiller Fallback auf Index 0: Der wäre nicht zwangsläufig in
    // typeBits enthalten und damit unzulässig. std::nullopt zwingt den
    // Aufrufer, den Fehler zu behandeln.
    return std::nullopt;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                                  VkMemoryPropertyFlags memoryProperties, Buffer* out,
                                  const void* data, VkDeviceSize dataSize)
{
    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    m_deviceFunctions->vkCreateBuffer(m_device, &bufferInfo, nullptr, &out->buffer);

    VkMemoryRequirements requirements = {};
    m_deviceFunctions->vkGetBufferMemoryRequirements(m_device, out->buffer, &requirements);

    // VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD ausschließen: ohne das
    // deviceCoherentMemory-Feature darf so ein Speichertyp nicht verwendet
    // werden. Die Vulkan-Validierung meckert sonst (auf AMD/RADV der Fall).
    const std::optional<uint32_t> memoryIndex = findMemoryType(requirements.memoryTypeBits,
                                                               memoryProperties,
                                                               VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD);
    if (!memoryIndex.has_value())
    {
        qFatal("No matching memory type (typeBits=0x%x, required=0x%x)",
               requirements.memoryTypeBits, unsigned(memoryProperties));
    }

    VkMemoryAllocateInfo allocateInfo = {};
    allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.allocationSize = requirements.size;
    allocateInfo.memoryTypeIndex = *memoryIndex;
    m_deviceFunctions->vkAllocateMemory(m_device, &allocateInfo, nullptr, &out->memory);
    m_deviceFunctions->vkBindBufferMemory(m_device, out->buffer, out->memory, 0);

    if (data != nullptr)
    {
        void* mapped = nullptr;
        m_deviceFunctions->vkMapMemory(m_device, out->memory, 0, dataSize, 0, &mapped);
        std::memcpy(mapped, data, size_t(dataSize));
        m_deviceFunctions->vkUnmapMemory(m_device, out->memory);
    }
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::destroyBuffer(Buffer* buffer)
{
    if (buffer->buffer != VK_NULL_HANDLE)
        m_deviceFunctions->vkDestroyBuffer(m_device, buffer->buffer, nullptr);
    if (buffer->memory != VK_NULL_HANDLE)
        m_deviceFunctions->vkFreeMemory(m_device, buffer->memory, nullptr);
    *buffer = {};
}
//----------------------------------------------------------------------------------------------------------------------

VkShaderModule VulkanRenderer::createShaderModule(const QString& path)
{
    // Der Pfad ist ein Qt-Ressourcenpfad (:/shaders/...). qt_add_resources hat
    // die SPIR-V-Dateien in die Binary eingebettet; QFile liest sie wie eine
    // normale Datei. Zur Laufzeit muss also keine .spv-Datei auf der Platte
    // liegen - das ist wichtig, wenn das Programm spaeter installiert wird.
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        qWarning("Could not load shader %s", qPrintable(path));
        return VK_NULL_HANDLE;
    }

    // SPIR-V ist ein Byte-Strom aus 32-Bit-Woertern. codeSize ist die Groesse
    // in Bytes, pCode zeigt auf die Wortfolge - daher der Cast.
    const QByteArray blob = file.readAll();

    VkShaderModuleCreateInfo shaderInfo = {};
    shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderInfo.codeSize = size_t(blob.size());
    shaderInfo.pCode = reinterpret_cast<const uint32_t*>(blob.constData());

    // Das Modul ist nur ein Container fuer den SPIR-V-Code. Ob der Code
    // gueltig ist, prueft der Treiber erst beim Erzeugen der Pipeline.
    VkShaderModule module = VK_NULL_HANDLE;
    m_deviceFunctions->vkCreateShaderModule(m_device, &shaderInfo, nullptr, &module);
    return module;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::createPipeline()
{
    const VkShaderModule vertexModule = createShaderModule(QStringLiteral(":/shaders/triangle.vert.spv"));
    const VkShaderModule fragmentModule = createShaderModule(QStringLiteral(":/shaders/triangle.frag.spv"));

    // Ohne beide Module laesst sich keine Pipeline bauen. Wuerden wir trotzdem
    // weiterlaufen, bekaeme vkCreateGraphicsPipelines einen Null-Handle und
    // der Treiber stuerzt ab. startNextFrame() cleart dann nur noch das Bild.
    if (vertexModule == VK_NULL_HANDLE || fragmentModule == VK_NULL_HANDLE)
    {
        qWarning("Could not create the shader modules - nothing will be drawn");
        return;
    }

    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertexModule;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragmentModule;
    stages[1].pName = "main";

    VkVertexInputBindingDescription binding = {};
    binding.binding = 0;
    binding.stride = sizeof(Vertex);
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    VkVertexInputAttributeDescription attributes[2] = {};
    attributes[0].location = 0;
    attributes[0].binding = 0;
    attributes[0].format = VK_FORMAT_R32G32B32_SFLOAT;
    attributes[0].offset = offsetof(Vertex, position);
    attributes[1].location = 1;
    attributes[1].binding = 0;
    attributes[1].format = VK_FORMAT_R32G32_SFLOAT;
    attributes[1].offset = offsetof(Vertex, texCoord);

    VkPipelineVertexInputStateCreateInfo vertexInput = {};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount = 1;
    vertexInput.pVertexBindingDescriptions = &binding;
    vertexInput.vertexAttributeDescriptionCount = 2;
    vertexInput.pVertexAttributeDescriptions = attributes;

    VkPipelineInputAssemblyStateCreateInfo inputAssembly = {};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo viewportState = {};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterizer = {};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.cullMode = VK_CULL_MODE_NONE;
    rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterizer.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisampling = {};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.rasterizationSamples = m_window->sampleCountFlagBits();

    // Der Default-Renderpass von QVulkanWindow hat einen Depth-Stencil-
    // Anhang. Auch wenn hier noch kein Tiefentest nötig ist, muss der State
    // deshalb gesetzt werden - sonst schlägt die Validierung an.
    VkPipelineDepthStencilStateCreateInfo depthStencil = {};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_FALSE;
    depthStencil.depthWriteEnable = VK_FALSE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_ALWAYS;

    VkPipelineColorBlendAttachmentState blendAttachment = {};
    blendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT
                                     | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    blendAttachment.blendEnable = VK_FALSE;

    VkPipelineColorBlendStateCreateInfo colorBlend = {};
    colorBlend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlend.attachmentCount = 1;
    colorBlend.pAttachments = &blendAttachment;

    const VkDynamicState dynamicStates[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dynamicState = {};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = 2;
    dynamicState.pDynamicStates = dynamicStates;

    VkPipelineLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = 1;
    layoutInfo.pSetLayouts = &m_descriptorSetLayout;
    m_deviceFunctions->vkCreatePipelineLayout(m_device, &layoutInfo, nullptr, &m_pipelineLayout);

    VkGraphicsPipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = 2;
    pipelineInfo.pStages = stages;
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterizer;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &colorBlend;
    pipelineInfo.pDynamicState = &dynamicState;
    pipelineInfo.layout = m_pipelineLayout;
    pipelineInfo.renderPass = m_window->defaultRenderPass();
    pipelineInfo.subpass = 0;

    const VkResult result = m_deviceFunctions->vkCreateGraphicsPipelines(
        m_device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &m_pipeline);

    if (result != VK_SUCCESS)
        qWarning("vkCreateGraphicsPipelines failed: %d", int(result));

    m_deviceFunctions->vkDestroyShaderModule(m_device, vertexModule, nullptr);
    m_deviceFunctions->vkDestroyShaderModule(m_device, fragmentModule, nullptr);
}
