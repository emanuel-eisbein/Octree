#pragma once

#include "Gpu/RenderPipeline.h"
#include <QVulkanWindow>

#include <memory>

namespace Gpu {

class RenderPipeline;
class QuadMesh;

// Minimaler Renderer: ein Viereck aus zwei Dreiecken (indiziert). Die
// Geometrie kommt aus Gpu::QuadMesh; der Renderer kennt nur noch die Handles
// und die Index-Anzahl. Die Dreiecksdaten stehen weiterhin im Code, werden
// aber derzeit nicht hochgeladen oder gezeichnet. Der Default-Renderpass,
// Command-Buffer, Swapchain und Synchronisation kommen von QVulkanWindow.
//
// Groessenabhaengige Ressourcen (eigenes Depth-Image, Framebuffers, ...)
// gehoeren spaeter in initSwapChainResources()/releaseSwapChainResources();
// Qt ruft die Hooks nach jedem Swapchain-Neuaufbau auf.
class VulkanRenderer : public QVulkanWindowRenderer
{
    private:

        using PipelinePtr = std::unique_ptr<RenderPipeline>;
        using MeshPtr     = std::unique_ptr<QuadMesh>;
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

        // Die Geometrie steckt komplett in QuadMesh. Die Klasse besitzt ihre
        // Buffer selbst und gibt sie im Destruktor frei; releaseResources()
        // setzt sie zurueck, solange das Device noch existiert.
        MeshPtr mMesh{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        // Pipeline und Layout stecken in Gpu::Pipeline. Die Klasse raeumt beides
        // selbst auf; releaseResources() gibt sie frei, solange das Device noch
        // existiert.
        PipelinePtr mPipeline{nullptr};
        //-------------------------------------------------------------------------------------------------------------- 
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
