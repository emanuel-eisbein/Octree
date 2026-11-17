#pragma once

#include <QImage>
#include <QVulkanWindow>

#include <optional>

namespace Gpu {

class VulkanRenderer : public QVulkanWindowRenderer
{
    public:

        explicit VulkanRenderer(QVulkanWindow* window);

        void initResources() override;
        void releaseResources() override;

        void startNextFrame() override;

    private:

        struct Buffer
        {
            VkBuffer buffer = VK_NULL_HANDLE;
            VkDeviceMemory memory = VK_NULL_HANDLE;
        };

        void createVertexBuffer();
        void createIndexBuffer();
        void createTexture();
        void createDescriptorSet();
        void createPipeline();

        VkShaderModule createShaderModule(const QString& path);
        void createBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                          VkMemoryPropertyFlags memoryProperties, Buffer* out,
                          const void* data = nullptr, VkDeviceSize dataSize = 0);
        void copyBuffer(VkBuffer source, VkBuffer destination, VkDeviceSize size);
        void destroyBuffer(Buffer* buffer);
        void transitionImageLayout(VkCommandBuffer commandBuffer, VkImage image,
                                   VkImageLayout oldLayout, VkImageLayout newLayout);

        void queryMemoryProperties();
        // Liefert den Index eines passenden Speichertyps oder std::nullopt,
        // wenn typeBits keinen Typ mit den gewuenschten Flags enthaelt.
        std::optional<uint32_t> findMemoryType(uint32_t typeBits, VkMemoryPropertyFlags required,
                                               VkMemoryPropertyFlags forbidden);

        static QImage createCheckerboardImage();

        QVulkanWindow* m_window = nullptr;
        QVulkanDeviceFunctions* m_deviceFunctions = nullptr;
        VkDevice m_device = VK_NULL_HANDLE;

        VkPhysicalDeviceMemoryProperties m_memoryProperties = {};
        bool m_memoryPropertiesQueried = false;

        Buffer m_vertexBuffer;
        Buffer m_indexBuffer;

        VkImage m_textureImage = VK_NULL_HANDLE;
        VkDeviceMemory m_textureMemory = VK_NULL_HANDLE;
        VkImageView m_textureView = VK_NULL_HANDLE;
        VkSampler m_sampler = VK_NULL_HANDLE;

        VkDescriptorSetLayout m_descriptorSetLayout = VK_NULL_HANDLE;
        VkDescriptorPool m_descriptorPool = VK_NULL_HANDLE;
        VkDescriptorSet m_descriptorSet = VK_NULL_HANDLE;

        VkPipelineLayout m_pipelineLayout = VK_NULL_HANDLE;
        VkPipeline m_pipeline = VK_NULL_HANDLE;
};
} // namespace Gpu
