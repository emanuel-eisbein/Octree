#pragma once

#include "Gui/Controler/TransformController.h"

#include <QVulkanWindow>
#include <QTimer>

#include <cmath>
#include <memory>
#include <qevent.h>

namespace Graphics 
{
    class Scene;
}

namespace Gpu::Rendering 
{
    class VulkanRenderer;
}

namespace Gpu 
{
    class VulkanEngine;
}

namespace Gui {

// QVulkanWindow-Subklasse: liefert den Renderer und stoesst beim Resize nur den
// naechsten Frame an. Swapchain, Present und das Neubauen der Swapchain bei
// Groessenaenderung erledigt QVulkanWindow selbst.
class VulkanWindow : public QVulkanWindow
{
    using Renderer  = Gpu::Rendering::VulkanRenderer;
    using EnginePtr = std::unique_ptr<Gpu::VulkanEngine>;
    using ScenePtr  = std::unique_ptr<Graphics::Scene>;
    using Transform = Gui::Controler::TransformController;
    
    public:

        VulkanWindow();
        ~VulkanWindow();
        bool initEngine();
        void releaseEngine();
        const auto* engine() const {return mEngine.get();}
        //-------------------------------------------------------------------------------------------------------------- 

    protected:

        QVulkanWindowRenderer* createRenderer() override;
        //-------------------------------------------------------------------------------------------------------------- 

        void resizeEvent(QResizeEvent* event) override;
        //-------------------------------------------------------------------------------------------------------------- 

        void mousePressEvent(QMouseEvent* event) override;
        void mouseReleaseEvent(QMouseEvent* event) override;
        void mouseMoveEvent(QMouseEvent* event) override;
        void wheelEvent(QWheelEvent* event) override;
        //--------------------------------------------------------------------------------------------------------------

    private:

        void buildScene();
        void draw();
        //--------------------------------------------------------------------------------------------------------------

        QPointF     mLastMousePosition;
        float       mFovy{M_PI_4};
        Renderer*   mRenderer{nullptr};
        EnginePtr   mEngine{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        ScenePtr    mScene{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        // QVulkanWindow zeichnet nur auf Anfrage. Waehrend des Ziehens soll
        // das Bild der Maus folgen, also wird mit fester Rate neu gezeichnet.
        // Der Timer entkoppelt die hohe Maus-Event-Rate von der Bildrate:
        // Ein requestUpdate() pro Maus-Event wuerde viele Frames ohne Pause
        // hintereinander starten, bevor die GPU den Frame-Slot freigegeben hat
        // (Validierungswarnung VUID-vkAcquireNextImageKHR-semaphore-01779).
        QTimer      mRenderTimer;
        Transform   mTransform;
        //-------------------------------------------------------------------------------------------------------------- 
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
