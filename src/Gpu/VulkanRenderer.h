#pragma once

#include "Gpu/Buffer.h"

#include <QVulkanWindow>

namespace Gpu {

class BufferFactory;

// Minimaler Renderer: links ein Dreieck (nicht indiziert), rechts ein Quad
// Das Drerieck ist auskommentiert und das quad hat die volle Größe
// (indiziert, zwei Dreiecke). Beide nutzen dieselbe Pipeline; getrennt werden
// sie nur durch Viewport/Scissor. Der Default-Renderpass, Command-Buffer,
// Swapchain und Synchronisation kommen von QVulkanWindow.
//
// Groessenabhaengige Ressourcen (eigenes Depth-Image, Framebuffers, ...)
// gehoeren spaeter in initSwapChainResources()/releaseSwapChainResources();
// Qt ruft die Hooks nach jedem Swapchain-Neuaufbau auf.
class VulkanRenderer : public QVulkanWindowRenderer
{
    private:

        using Buffer = Gpu::Buffer;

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

        void createVertexBuffer();
        //--------------------------------------------------------------------------------------------------------------

        void createIndexBuffer();
        //--------------------------------------------------------------------------------------------------------------

        VkShaderModule createShaderModule(const QString& path);
        //--------------------------------------------------------------------------------------------------------------

        void createPipeline();
        //--------------------------------------------------------------------------------------------------------------

        QVulkanWindow*          mWindow          = nullptr;
        VkDevice                mDevice          = VK_NULL_HANDLE;
        QVulkanDeviceFunctions* mDeviceFunctions = nullptr;
        //--------------------------------------------------------------------------------------------------------------

        // mVertexBuffer + mIndexBuffer: 4 Vertices + 6 Indizes (vkCmdDrawIndexed).
        BufferFactory* mBufferFactory{nullptr};
        Buffer         mVertexBuffer{};
        Buffer         mIndexBuffer{};
        //--------------------------------------------------------------------------------------------------------------

        VkPipelineLayout mPipelineLayout = VK_NULL_HANDLE;
        VkPipeline       mPipeline       = VK_NULL_HANDLE;
        //-------------------------------------------------------------------------------------------------------------- 
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
