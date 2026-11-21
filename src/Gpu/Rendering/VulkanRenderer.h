#pragma once


#include "Gpu/VulkanEngine.h"
#include "Gui/Controler/TransformController.h"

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

        using Mesh                = Meshes::CubeMesh;
        using RenderObjectPtr     = std::unique_ptr<RenderObject>;
        using EnginePtr           = std::unique_ptr<VulkanEngine>;
        using TransformController = Gui::Controler::TransformController;
        //using VertexFormat    = Rendering::VertexFormat;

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
        //static constexpr VertexFormat kVertexFormat = VertexFormat::RenderPNTCVertex;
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

        void mouseDragged(float dx, float dy, bool controlPressed);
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

        // View-Matrix: Kamera im Weltraum. Sie ist fest, weil sich die Kamera
        // in diesem Beispiel nicht bewegt. Die Projektion entsteht pro Frame
        // in startNextFrame(), weil sie vom Fensterseitenverhaeltnis abhaengt.
        glm::mat4 mViewMatrix{1.0f};
        //--------------------------------------------------------------------------------------------------------------

        TransformController  mTransformController{};
        RenderObjectPtr      mRenderObject{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        // Gesetzt von mouseDragged(), ausgewertet am Ende von startNextFrame():
        // dann ist der Frame abgeschlossen und requestUpdate() erlaubt.
        bool mNeedsRedraw{false};
        //-------------------------------------------------------------------------------------------------------------- 
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
