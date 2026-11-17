#pragma once

#include <QVulkanWindow>

#include <optional>

namespace Gpu {

// Minimaler Renderer: ein Dreieck mit festen Eckfarben (siehe Shader). Der
// Default-Renderpass, Command-Buffer, Swapchain und Synchronisation kommen von
// QVulkanWindow.
//
// Groessenabhaengige Ressourcen (eigenes Depth-Image, Framebuffers, ...)
// gehoeren spaeter in initSwapChainResources()/releaseSwapChainResources();
// Qt ruft die Hooks nach jedem Swapchain-Neuaufbau auf.
class VulkanRenderer : public QVulkanWindowRenderer
{
    public:

        explicit VulkanRenderer(QVulkanWindow* window);
        //-------------------------------------------------------------------------------------------------------------- 

        void startNextFrame() override;
        //--------------------------------------------------------------------------------------------------------------

        void initResources() override;
        //--------------------------------------------------------------------------------------------------------------

        void releaseResources() override;
        //--------------------------------------------------------------------------------------------------------------

    private:

        struct Buffer
        {
            VkBuffer       buffer = VK_NULL_HANDLE;
            VkDeviceMemory memory = VK_NULL_HANDLE;
        };
        //--------------------------------------------------------------------------------------------------------------

        void queryMemoryProperties();
        //--------------------------------------------------------------------------------------------------------------

        // Liefert den Index eines passenden Speichertyps oder std::nullopt,
        // wenn typeBits keinen Typ mit den gewuenschten Flags enthaelt.
        std::optional<uint32_t> findMemoryType
        (
            uint32_t typeBits, 
            VkMemoryPropertyFlags required,
            VkMemoryPropertyFlags forbidden
        );
        //--------------------------------------------------------------------------------------------------------------

        void createBuffer
        (
            VkDeviceSize size, 
            VkBufferUsageFlags usage,
            VkMemoryPropertyFlags memoryProperties, 
            Buffer* out,
            const void* data = nullptr, 
            VkDeviceSize dataSize = 0
        );
        //--------------------------------------------------------------------------------------------------------------

        void copyBuffer(VkBuffer source, VkBuffer destination, VkDeviceSize size);
        //--------------------------------------------------------------------------------------------------------------

        void destroyBuffer(Buffer* buffer);
        //--------------------------------------------------------------------------------------------------------------

        void createVertexBuffer();
        //--------------------------------------------------------------------------------------------------------------

        VkShaderModule createShaderModule(const QString& path);
        //--------------------------------------------------------------------------------------------------------------

        void createPipeline();
        //--------------------------------------------------------------------------------------------------------------

        QVulkanWindow*          mWindow          = nullptr;
        VkDevice                mDevice          = VK_NULL_HANDLE;
        QVulkanDeviceFunctions* mDeviceFunctions = nullptr;
        //--------------------------------------------------------------------------------------------------------------

        VkPhysicalDeviceMemoryProperties mMemoryProperties = {};
        bool mMemoryPropertiesQueried = false;
        //--------------------------------------------------------------------------------------------------------------

        Buffer           mVertexBuffer{};
        VkPipelineLayout mPipelineLayout = VK_NULL_HANDLE;
        VkPipeline       mPipeline       = VK_NULL_HANDLE;
        //-------------------------------------------------------------------------------------------------------------- 
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
