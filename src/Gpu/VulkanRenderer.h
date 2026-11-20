#pragma once

#include "Gpu/Pipeline/RenderPipeline.h"
#include "Gpu/Vertices.h"
#include "Gpu/VulkanEngine.h"

#include <QVulkanWindow>

#include <memory>

namespace Gpu {

namespace Pipeline
{
    class PipelineFactory;
}

namespace Meshes 
{
    class QuadMesh;
}

class Texture;
class VulkanEngine;
class RennderObject;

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

        using PipelineFactory = Pipeline::PipelineFactory;
        using RenderPipeline  = Pipeline::RenderPipeline;
        using QuadMesh        = Meshes::QuadMesh;
        using RenderObjectPtr = std::unique_ptr<RennderObject>;
        using FactoryPtr      = std::unique_ptr<PipelineFactory>;
        using PipelinePtr     = std::unique_ptr<RenderPipeline>;
        using MeshPtr         = std::unique_ptr<QuadMesh>;
        using TexturePtr      = std::unique_ptr<Texture>;
        using EnginePtr       = std::unique_ptr<VulkanEngine>;
        //--------------------------------------------------------------------------------------------------------------

        // Umschalter zwischen den beiden Quad-Varianten:
        //
        //   RenderPCVertx   -> triangle.vert/frag, Farbe pro Vertex, keine Textur
        //   RenderPTCVertex -> textured.vert/frag, Textur + Farbe pro Vertex
        //
        // Mesh, Pipeline und (bei der texturierten Variante) Textur benutzen
        // denselben Wert, damit Vertex-Layout und Shader zusammenpassen.
        static constexpr VertexFormat kVertexFormat = VertexFormat::RenderPNTCVertex;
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
        void createTexture();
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

        EnginePtr               mEngine{nullptr};        
        //--------------------------------------------------------------------------------------------------------------

        // Die Factory erzeugt die Pipeline und besitzt deren Vulkan-Handles.
        // Sie muss deshalb laenger leben als mPipeline; releaseResources()
        // gibt in umgekehrter Reihenfolge frei.
        FactoryPtr mFactory{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        // Die Geometrie steckt komplett in QuadMesh. Die Klasse besitzt ihre
        // Buffer selbst und gibt sie im Destruktor frei; releaseResources()
        // setzt sie zurueck, solange das Device noch existiert.
        MeshPtr mMesh{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        // Pipeline und Layout. RenderPipeline::~RenderPipeline() raeumt beides
        // ueber die Factory auf; releaseResources() gibt das Objekt frei,
        // solange das Device noch existiert.
        PipelinePtr mPipeline{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        // Nur bei VertexFormat::RenderPTCVertex vorhanden. Die Textur haelt
        // Image, Sampler und Descriptor-Set selbst.
        TexturePtr mTexture{nullptr};
        //-------------------------------------------------------------------------------------------------------------- 

        //RenderObjectPtr mRenderObject{nullptr};
        //-------------------------------------------------------------------------------------------------------------- 
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
