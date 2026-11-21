#include "Texture.h"

#include "Gpu/VulkanEngine.h"
#include "Gpu/BufferFactory.h"

#include <cassert>
#include <cstdio>
#include <optional>
#include <vulkan/vulkan_core.h>

using namespace Gpu::Rendering;

namespace {

// Liefert den Index eines Speichertyps, der alle gewuenschten Flags hat, oder
// std::nullopt, wenn typeBits keinen passenden Typ enthaelt. Gleiches Muster
// wie in BufferFactory, hier fuer das Image noetig.
std::optional<uint32_t> findMemoryType
(
    uint32_t typeBits,
    VkMemoryPropertyFlags required,
    VkPhysicalDeviceMemoryProperties memoryProperties
){
    for (uint32_t i = 0; i < memoryProperties.memoryTypeCount; ++i)
    {
        const VkMemoryPropertyFlags flags = memoryProperties.memoryTypes[i].propertyFlags;

        if ((typeBits & (1u << i)) != 0 && (flags & required) == required)
        {
            return i;
        }
    }

    return std::nullopt;
}
//----------------------------------------------------------------------------------------------------------------------

// Wechselt das Layout des Images. Beim ersten Wechsel (UNDEFINED) sind die
// Inhalte noch undefiniert, danach muss die vorherige Schreiboperation
// sichtbar gemacht werden.
void transitionImageLayout
(
    VkCommandBuffer commandBuffer,
    VkImage image,
    VkImageLayout oldLayout,
    VkImageLayout newLayout
){
    VkImageMemoryBarrier barrier = {};
    barrier.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout           = oldLayout;
    barrier.newLayout           = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image               = image;
    barrier.subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };

    VkPipelineStageFlags sourceStage      = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    VkPipelineStageFlags destinationStage = VK_PIPELINE_STAGE_TRANSFER_BIT;

    if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)
    {
        // Kopie -> Fragment-Shader: TRANSFER_WRITE muss fuer SAMPLED sichtbar
        // werden, bevor der Shader das Image liest.
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        sourceStage      = VK_PIPELINE_STAGE_TRANSFER_BIT;
        destinationStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    }
    else
    {
        // UNDEFINED -> TRANSFER_DST: Vorher gibt es nichts zu synchronisieren.
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    }

    vkCmdPipelineBarrier
    (
        commandBuffer,
        sourceStage,
        destinationStage,
        0,
        0,
        nullptr,
        0,
        nullptr,
        1,
        &barrier
    );
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace ---------------------------------------------------------------------------------------------------------

Texture::Texture
(
//    VkDevice device,
//    VkPhysicalDevice physicalDevice,
//    VkCommandPool commandPool,
//    VkQueue queue
    VulkanEngine* engine
) noexcept
//: mDevice(device)
//, mPhysicalDevice(physicalDevice)
//, mCommandPool(commandPool)
//, mQueue(queue)
: mEngine(engine)
{
    mIsValid = (mEngine != nullptr && mEngine->isValid());
}
//----------------------------------------------------------------------------------------------------------------------

Texture::~Texture()
{
    destroy();

    mEngine  = nullptr;
    mIsValid = false;
}
//----------------------------------------------------------------------------------------------------------------------

bool Texture::create
(
    const uint8_t* rgbaPixels,
    uint32_t width,
    uint32_t height,
    VkDescriptorSetLayout setLayout
){
    if (!isValid())
    {
        fprintf(stderr, "Texture: missing device, physical device, command pool or queue\n");
        return false;
    }

    if (rgbaPixels == nullptr || width == 0 || height == 0 || setLayout == VK_NULL_HANDLE)
    {
        fprintf(stderr, "Texture: invalid pixel data or descriptor set layout\n");
        return false;
    }

    // Neuaufbau: Eine alte Textur inklusive Descriptor-Set wuerde sonst bis
    // zum Ende des Devices im Speicher bleiben.
    destroy();

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType     = VK_IMAGE_TYPE_2D;
    imageInfo.format        = VK_FORMAT_R8G8B8A8_SRGB;
    imageInfo.extent        = { width, height, 1 };
    imageInfo.mipLevels     = 1;
    imageInfo.arrayLayers   = 1;
    imageInfo.samples       = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling        = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage         = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imageInfo.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VkResult result = vkCreateImage(mEngine->device(), &imageInfo, nullptr, &mImage);
    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "vkCreateImage failed: %d\n", int(result));
        // Bei einem Fehler ist das Ausgabe-Handle undefiniert; destroy()
        // darf es deshalb nicht anfassen.
        mImage = VK_NULL_HANDLE;
        destroy();
        return false;
    }

    VkMemoryRequirements requirements = {};
    vkGetImageMemoryRequirements(mEngine->device(), mImage, &requirements);

    VkPhysicalDeviceMemoryProperties memoryProperties = {};
    vkGetPhysicalDeviceMemoryProperties(mEngine->physicalDevice(), &memoryProperties);

    const std::optional<uint32_t> memoryIndex = findMemoryType
    (
        requirements.memoryTypeBits,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
        memoryProperties
    );

    if (!memoryIndex.has_value())
    {
        fprintf(stderr, "Texture: no suitable device-local memory type\n");
        destroy();
        return false;
    }

    VkMemoryAllocateInfo allocateInfo = {};
    allocateInfo.sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.allocationSize  = requirements.size;
    allocateInfo.memoryTypeIndex = *memoryIndex;

    result = vkAllocateMemory(mEngine->device(), &allocateInfo, nullptr, &mImageMemory);
    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "vkAllocateMemory failed for the texture: %d\n", int(result));
        destroy();
        return false;
    }

    result = vkBindImageMemory(mEngine->device(), mImage, mImageMemory, 0);
    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "vkBindImageMemory failed: %d\n", int(result));
        destroy();
        return false;
    }

    if (!uploadPixels(rgbaPixels, width, height))
    {
        destroy();
        return false;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType                           = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image                           = mImage;
    viewInfo.viewType                        = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format                          = VK_FORMAT_R8G8B8A8_SRGB;
    viewInfo.subresourceRange                = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };

    result = vkCreateImageView(mEngine->device(), &viewInfo, nullptr, &mImageView);
    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "vkCreateImageView failed: %d\n", int(result));
        destroy();
        return false;
    }

    // Linear filtern, an den Raendern klemmen. Mipmaps gibt es (noch) keine.
    VkSamplerCreateInfo samplerInfo = {};
    samplerInfo.sType        = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter    = VK_FILTER_LINEAR;
    samplerInfo.minFilter    = VK_FILTER_LINEAR;
    samplerInfo.mipmapMode   = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.maxLod       = 1.0f;

    result = vkCreateSampler(mEngine->device(), &samplerInfo, nullptr, &mSampler);
    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "vkCreateSampler failed: %d\n", int(result));
        destroy();
        return false;
    }

    // Pool nur fuer diesen einen Descriptor-Set; das Set-Layout kommt von der
    // texturierten Pipeline und bleibt Eigentum der PipelineFactory.
    VkDescriptorPoolSize poolSize = {};
    poolSize.type            = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSize.descriptorCount = 1;

    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets       = 1;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes    = &poolSize;

    result = vkCreateDescriptorPool(mEngine->device(), &poolInfo, nullptr, &mDescriptorPool);
    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "vkCreateDescriptorPool failed: %d\n", int(result));
        destroy();
        return false;
    }

    VkDescriptorSetAllocateInfo setInfo = {};
    setInfo.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    setInfo.descriptorPool     = mDescriptorPool;
    setInfo.descriptorSetCount = 1;
    setInfo.pSetLayouts        = &setLayout;

    result = vkAllocateDescriptorSets(mEngine->device(), &setInfo, &mDescriptorSet);
    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "vkAllocateDescriptorSets failed: %d\n", int(result));
        mDescriptorSet = VK_NULL_HANDLE;
        destroy();
        return false;
    }

    VkDescriptorImageInfo imageDescriptor = {};
    imageDescriptor.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    imageDescriptor.imageView   = mImageView;
    imageDescriptor.sampler     = mSampler;

    VkWriteDescriptorSet write = {};
    write.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet          = mDescriptorSet;
    write.dstBinding      = 0;
    write.descriptorCount = 1;
    write.descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo      = &imageDescriptor;

    vkUpdateDescriptorSets(mEngine->device(), 1, &write, 0, nullptr);

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

void Texture::destroy()
{
    // Ohne Device koennen die Handles nicht freigegeben werden. Das passiert
    // nur, wenn das Device schon weg ist; dann hat der Aufrufer die Objekte
    // ohnehin entsorgt.
    if (!isValid())
    {
        mImage          = VK_NULL_HANDLE;
        mImageMemory    = VK_NULL_HANDLE;
        mImageView      = VK_NULL_HANDLE;
        mSampler        = VK_NULL_HANDLE;
        mDescriptorPool = VK_NULL_HANDLE;
        mDescriptorSet  = VK_NULL_HANDLE;
        return;
    }

    // Der Pool gibt die Descriptor-Sets automatisch frei.
    if (mDescriptorPool != VK_NULL_HANDLE)
    {
        vkDestroyDescriptorPool(mEngine->device(), mDescriptorPool, nullptr);
        mDescriptorPool = VK_NULL_HANDLE;
        mDescriptorSet  = VK_NULL_HANDLE;
    }

    if (mSampler != VK_NULL_HANDLE)
    {
        vkDestroySampler(mEngine->device(), mSampler, nullptr);
        mSampler = VK_NULL_HANDLE;
    }

    if (mImageView != VK_NULL_HANDLE)
    {
        vkDestroyImageView(mEngine->device(), mImageView, nullptr);
        mImageView = VK_NULL_HANDLE;
    }

    if (mImage != VK_NULL_HANDLE)
    {
        vkDestroyImage(mEngine->device(), mImage, nullptr);
        mImage = VK_NULL_HANDLE;
    }

    if (mImageMemory != VK_NULL_HANDLE)
    {
        vkFreeMemory(mEngine->device(), mImageMemory, nullptr);
        mImageMemory = VK_NULL_HANDLE;
    }
}
//----------------------------------------------------------------------------------------------------------------------

bool Texture::uploadPixels(const uint8_t* rgbaPixels, uint32_t width, uint32_t height)
{
    assert(mEngine != nullptr);
    // Staging-Buffer ueber die BufferFactory: host-sichtbar, mit den Pixeln
    // gefuellt, als Quelle der Kopie.
    auto* factory = mEngine->bufferFactory();// (mDevice, mPhysicalDevice);
    if (factory == nullptr || !factory->isValid())
    {
        fprintf(stderr, "Texture: could not create a staging BufferFactory\n");
        return false;
    }

    const VkDeviceSize byteSize = VkDeviceSize(width) * VkDeviceSize(height) * 4u;

    Buffer staging;
    if (!factory->createBuffer
    (
        byteSize,
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &staging,
        rgbaPixels,
        byteSize
    ))
    {
        fprintf(stderr, "Texture: could not create the staging buffer\n");
        return false;
    }

    VkCommandBufferAllocateInfo allocateInfo = {};
    allocateInfo.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocateInfo.commandPool        = mEngine->commandPool();
    allocateInfo.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocateInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    VkResult result = vkAllocateCommandBuffers(mEngine->device(), &allocateInfo, &commandBuffer);

    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "Texture: vkAllocateCommandBuffers failed: %d\n", int(result));
        factory->destroyBuffer(&staging);
        return false;
    }

    // Einmal-Command-Buffer: aufnehmen, abschicken, warten, freigeben.
    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    bool uploaded = vkBeginCommandBuffer(commandBuffer, &beginInfo) == VK_SUCCESS;

    if (uploaded)
    {
        transitionImageLayout
        (
            commandBuffer,
            mImage,
            VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
        );

        VkBufferImageCopy region = {};
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageOffset      = { 0, 0, 0 };
        region.imageExtent      = { width, height, 1 };

        vkCmdCopyBufferToImage
        (
            commandBuffer,
            staging.buffer,
            mImage,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            1,
            &region
        );

        transitionImageLayout
        (
            commandBuffer,
            mImage,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
        );

        uploaded = vkEndCommandBuffer(commandBuffer) == VK_SUCCESS;
    }

    if (uploaded)
    {
        VkSubmitInfo submitInfo = {};
        submitInfo.sType              = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers    = &commandBuffer;

        uploaded = vkQueueSubmit(mEngine->queue(), 1, &submitInfo, VK_NULL_HANDLE) == VK_SUCCESS
                && vkQueueWaitIdle(mEngine->queue()) == VK_SUCCESS;
    }

    vkFreeCommandBuffers(mEngine->device(), mEngine->commandPool(), 1, &commandBuffer);
    factory->destroyBuffer(&staging);

    if (!uploaded)
    {
        fprintf(stderr, "Texture: uploading the pixels failed\n");
    }

    return uploaded;
}
//----------------------------------------------------------------------------------------------------------------------
