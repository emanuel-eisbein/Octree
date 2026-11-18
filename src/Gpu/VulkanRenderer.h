#pragma once

#include "Gpu/Buffer.h"

#include <QVulkanWindow>

#include <memory>

namespace Gpu {

class BufferFactory;

// Minimaler Renderer: ein Viereck aus zwei Dreiecken (indiziert). Die
// Dreiecksdaten stehen weiterhin im Code, werden aber derzeit weder
// hochgeladen noch gezeichnet. Der Default-Renderpass, Command-Buffer,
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
        // Die Factory wird per unique_ptr gehalten: Sie wird zwar in
        // releaseResources() zurueckgesetzt, kann aber auch dann nicht leaken,
        // wenn der Renderer ohne vorheriges initResources() zerstoert wird.
        std::unique_ptr<BufferFactory> mBufferFactory;
        Buffer                         mVertexBuffer{};
        Buffer                         mIndexBuffer{};
        //--------------------------------------------------------------------------------------------------------------

        VkPipelineLayout mPipelineLayout = VK_NULL_HANDLE;
        VkPipeline       mPipeline       = VK_NULL_HANDLE;
        //-------------------------------------------------------------------------------------------------------------- 
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
