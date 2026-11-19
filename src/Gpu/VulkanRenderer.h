#pragma once

#include "Gpu/Buffer.h"

#include <QVulkanWindow>

#include <memory>

namespace Gpu {

class BufferFactory;
class Pipeline;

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

        using Buffer            = Gpu::Buffer;
        using BufferFactoryPtr  = std::unique_ptr<BufferFactory>;
        using PiplinePtr        = std::unique_ptr<Pipeline>;
        //-------------------------------------------------------------------------------------------------------------- 
    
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

        void createPipeline();
        //--------------------------------------------------------------------------------------------------------------

        /// @brief a reference pointer to the calling VulkanWindow
        QVulkanWindow*          mWindow          = nullptr;
        //--------------------------------------------------------------------------------------------------------------
        
        /// @brief a Qt wrapper for the vulkan_core functions, the VulkanWindow is the owner 
        QVulkanDeviceFunctions* mDeviceFunctions = nullptr;
        //--------------------------------------------------------------------------------------------------------------

        /// @brief the logical device
        VkDevice                mDevice          = VK_NULL_HANDLE;
        //--------------------------------------------------------------------------------------------------------------

        // mVertexBuffer + mIndexBuffer: 4 Vertices + 6 Indizes (vkCmdDrawIndexed).
        // Die Factory wird per unique_ptr gehalten: Sie wird zwar in
        // releaseResources() zurueckgesetzt, kann aber auch dann nicht leaken,
        // wenn der Renderer ohne vorheriges initResources() zerstoert wird.
        BufferFactoryPtr mBufferFactory;
        Buffer           mVertexBuffer{};
        Buffer           mIndexBuffer{};
        //--------------------------------------------------------------------------------------------------------------

        // Pipeline und Layout stecken in Gpu::Pipeline. Die Klasse raeumt beides
        // selbst auf; releaseResources() gibt sie frei, solange das Device noch
        // existiert.
        PiplinePtr mPipeline;
        //-------------------------------------------------------------------------------------------------------------- 
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
