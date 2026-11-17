#pragma once

#include <QVulkanWindow>

namespace Gpu {

// Minimaler Renderer: keine Shader, keine Pipeline - nur den Default-Renderpass
// oeffnen, das Swapchain-Image clearen und den Renderpass wieder schliessen.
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

        uint32_t findMemoryType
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

        QVulkanWindow*          mWindow          = nullptr;
        VkDevice                mDevice          = VK_NULL_HANDLE;
        QVulkanDeviceFunctions* mDeviceFunctions = nullptr;

        VkPhysicalDeviceMemoryProperties mMemoryProperties = {};
        bool mMemoryPropertiesQueried = false;

        Buffer mVertexBuffer{};
        //-------------------------------------------------------------------------------------------------------------- 
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
