#pragma once

//#include "Gpu/Pipeline/RenderPipeline.h"
#include "Gpu/Rendering/Vertices.h"
#include "Gpu/VulkanEngine.h"

#include <QVulkanWindow>

#include <glm/glm.hpp>

#include <memory>

namespace Gpu
{
    class VulkanEngine;
    
    namespace Gpu::Pipeline
    {
        class PipelineFactory;
    }

    namespace Meshes 
    {
        class CubeMesh;
    }
}

namespace Gpu::Rendering {

class Texture;
class RenderObject;

// Minimaler Renderer: ein Wuerfel mit Textur. Die Geometrie kommt aus
// Gpu::CubeMesh; der Renderer kennt nur die Handles, die Index-Anzahl und die
// View-Matrix. Der Default-Renderpass, Command-Buffer, Swapchain und
// Synchronisation kommen von QVulkanWindow.
//
// Objekt- und View-Matrix gehen pro Draw als Push-Constants an den
// Vertex-Shader; die Projektion entsteht pro Frame aus dem Seitenverhaeltnis.
// Die Objektmatrix gehoert eigentlich in RenderObject - solange der Renderer
// sein Mesh selbst haelt, schiebt er die Einheitsmatrix.
//
// Groessenabhaengige Ressourcen (eigenes Depth-Image, Framebuffers, ...)
// gehoeren spaeter in initSwapChainResources()/releaseSwapChainResources();
// Qt ruft die Hooks nach jedem Swapchain-Neuaufbau auf.
class VulkanRenderer : public QVulkanWindowRenderer
{
    private:

        //using PipelineFactory = Pipeline::PipelineFactory;
        //using RenderPipeline  = Pipeline::RenderPipeline;
        using Mesh            = Meshes::CubeMesh;
        using RenderObjectPtr = std::unique_ptr<RenderObject>;
        //using FactoryPtr      = std::unique_ptr<PipelineFactory>;
        //using PipelinePtr     = std::unique_ptr<RenderPipeline>;
        //using MeshPtr         = std::unique_ptr<Mesh>;
        //using TexturePtr      = std::unique_ptr<Texture>;
        using EnginePtr       = std::unique_ptr<VulkanEngine>;
    
        using VertexFormat = Rendering::VertexFormat;

        //--------------------------------------------------------------------------------------------------------------

        // Umschalter zwischen den Vertex-Varianten:
        //
        //   RenderPCVertex  -> triangle.vert/frag, Farbe pro Vertex, keine Textur
        //   RenderPTCVertex -> textured.vert/frag, Textur + Farbe pro Vertex
        //   RenderPNTCVertex -> renderPNTC.vert/frag, zusaetzlich Normale und
        //                       Push-Constants fuer Objekt-/View-Matrix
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

        //void createPipeline();
        //void createTexture();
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
        //FactoryPtr mFactory{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        // Die Geometrie steckt komplett in CubeMesh. Die Klasse besitzt ihre
        // Buffer selbst und gibt sie im Destruktor frei; releaseResources()
        // setzt sie zurueck, solange das Device noch existiert.
        //MeshPtr mMesh{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        // View-Matrix: Kamera im Weltraum. Sie ist fest, weil sich die Kamera
        // in diesem Beispiel nicht bewegt. Die Projektion entsteht pro Frame
        // in startNextFrame(), weil sie vom Fensterseitenverhaeltnis abhaengt.
        glm::mat4 mViewMatrix{1.0f};
        //--------------------------------------------------------------------------------------------------------------

        // Pipeline und Layout. RenderPipeline::~RenderPipeline() raeumt beides
        // ueber die Factory auf; releaseResources() gibt das Objekt frei,
        // solange das Device noch existiert.
        //PipelinePtr mPipeline{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        // Nur bei den texturierten Formaten (PTC, PNTC) vorhanden. Die Textur
        // haelt Image, Sampler und Descriptor-Set selbst.
        //TexturePtr mTexture{nullptr};
        //-------------------------------------------------------------------------------------------------------------- 

        RenderObjectPtr mRenderObject{nullptr};
        //-------------------------------------------------------------------------------------------------------------- 
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
