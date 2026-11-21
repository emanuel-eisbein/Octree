#pragma once

#include "Gpu/Rendering/VulkanRenderer.h"
#include <QVulkanWindow>

namespace Gpu::Rendering 
{
    class VulkanRendere;
}

namespace Gui {

// QVulkanWindow-Subklasse: liefert den Renderer und stoesst beim Resize nur den
// naechsten Frame an. Swapchain, Present und das Neubauen der Swapchain bei
// Groessenaenderung erledigt QVulkanWindow selbst.
class VulkanWindow : public QVulkanWindow
{
    using Renderer = Gpu::Rendering::VulkanRenderer;
    
    public:

        VulkanWindow();
        ~VulkanWindow();
        //-------------------------------------------------------------------------------------------------------------- 

    protected:

        QVulkanWindowRenderer* createRenderer() override;
        //-------------------------------------------------------------------------------------------------------------- 

        void resizeEvent(QResizeEvent* event) override;
        //-------------------------------------------------------------------------------------------------------------- 

        void mousePressEvent(QMouseEvent* event) override;
        void mouseReleaseEvent(QMouseEvent* event) override;
        void mouseMoveEvent(QMouseEvent* event) override;
        //--------------------------------------------------------------------------------------------------------------

    private:

        QPointF mLastMousePosition;
        Renderer* mRenderer{nullptr};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
