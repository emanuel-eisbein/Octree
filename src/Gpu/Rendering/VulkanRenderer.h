#pragma once

#include "Gui/VulkanWindow.h"
#include "Gpu/GpuArray.hpp"
#include "Gui/GuiParameter.h"

namespace Graphics 
{
    class Scene;
}

namespace Gui
{
    //class VulkanWindow;
}

namespace Gpu::Rendering {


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

        using Scene               = Graphics::Scene;
        using VulkanWindow        = Gui::VulkanWindow;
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

        explicit VulkanRenderer(VulkanWindow* window);
        //-------------------------------------------------------------------------------------------------------------- 

        void startNextFrame() override;
        //--------------------------------------------------------------------------------------------------------------

        void initResources() override;
        //--------------------------------------------------------------------------------------------------------------

        void releaseResources() override;
        //--------------------------------------------------------------------------------------------------------------

        void setScene(Scene* scene) {mScene = scene;}
        //--------------------------------------------------------------------------------------------------------------

        // Loest die Rueckverbindung zum Fenster. Das VulkanWindow ruft das in
        // seinem Destruktor auf: Danach darf releaseResources() nicht mehr auf
        // Fenster-Mitglieder zugreifen, weil die zu diesem Zeitpunkt bereits
        // zerstoert sind.
        void detachWindow() {mWindow = nullptr;}
        //--------------------------------------------------------------------------------------------------------------

    private:

        /// @brief a reference pointer to the calling VulkanWindow
        VulkanWindow*          mWindow          = nullptr;
        //--------------------------------------------------------------------------------------------------------------
        
        /// @brief a Qt wrapper for the vulkan_core functions, the VulkanWindow is the owner 
        QVulkanDeviceFunctions* mDeviceFunctions = nullptr;
        //--------------------------------------------------------------------------------------------------------------

        /// @brief the logical device
        VkDevice                mDevice          = VK_NULL_HANDLE;
        //--------------------------------------------------------------------------------------------------------------

        Scene*         mScene{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        // Lichtparameter: host-sichtbarer, gemappter Storage-Buffer. Der
        // Renderer kopiert pro Frame den aktuellen Gui-Zustand hinein und
        // bindet ihn als Descriptor-Set 0 an die PN-Pipeline.
        using Light = Gui::LightParameter;
        std::unique_ptr<Gpu::GpuArray<Light>> mLightParams{};
        VkDescriptorPool                      mLightPool{VK_NULL_HANDLE};
        VkDescriptorSet                       mLightSet{VK_NULL_HANDLE};
        //-------------------------------------------------------------------------------------------------------------- 
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
