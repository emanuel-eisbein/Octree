#pragma once

#include "Gui/Controler/TransformController.h"
#include "Simulation/Simulatior.h"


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

class MainControlPanel;

// QVulkanWindow-Subklasse: liefert den Renderer und stoesst beim Resize nur den
// naechsten Frame an. Swapchain, Present und das Neubauen der Swapchain bei
// Groessenaenderung erledigt QVulkanWindow selbst.
class VulkanWindow : public QVulkanWindow
{
    using Renderer  = Gpu::Rendering::VulkanRenderer;
    using EnginePtr = std::unique_ptr<Gpu::VulkanEngine>;
    using Scene     = Graphics::Scene;
    using ScenePtr  = std::unique_ptr<Scene>;
    using Transform = Gui::Controler::TransformController;
    using SimPtr    = std::unique_ptr<Simulation::Simulatior>;
    
    public:

        VulkanWindow(MainControlPanel* controlPanel);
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

        // Callback fuer QVulkanWindow::setQueueCreateInfoModifier. Qt hat zu
        // diesem Zeitpunkt bereits einen Eintrag fuer die Graphics-Familie
        // angelegt; hier kommt die Compute-Queue dazu.
        void requestComputeQueue
        (
            const VkQueueFamilyProperties* queueFamilies,
            uint32_t                       queueFamilyCount,
            QList<VkDeviceQueueCreateInfo>& createInfos
        );
        //--------------------------------------------------------------------------------------------------------------

        void buildScene();
        void draw();
        void startStopSimulation(bool running);
        //--------------------------------------------------------------------------------------------------------------

        QPointF     mLastMousePosition;
        float       mFovy{M_PI_4};
        Renderer*   mRenderer{nullptr};
        SimPtr      mSimulation{nullptr};
        EnginePtr   mEngine{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        // Von requestComputeQueue() gesetzt. Die Compute-Queue wird in
        // initEngine() mit vkGetDeviceQueue() abgeholt.
        bool         mHasComputeQueue{false};
        uint32_t     mComputeQueueFamilyIndex{0};
        uint32_t     mComputeQueueIndex{0};
        //--------------------------------------------------------------------------------------------------------------

        // Laeuft der Simulation-Thread? Der Zeiger auf dieses struct geht an
        // den Simulatior; es muss daher laenger leben als mSimulation.
        //Simulation::Simulatior::Parameter mSimulationParameter{};
        //--------------------------------------------------------------------------------------------------------------

        ScenePtr    mScene{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        // QVulkanWindow zeichnet nur auf Anfrage. Waehrend des Ziehens soll
        // das Bild der Maus folgen, also wird mit fester Rate neu gezeichnet.
        // Der Timer entkoppelt die hohe Maus-Event-Rate von der Bildrate:
        // Ein requestUpdate() pro Maus-Event wuerde viele Frames ohne Pause
        // hintereinander starten, bevor die GPU den Frame-Slot freigegeben hat
        // (Validierungswarnung VUID-vkAcquireNextImageKHR-semaphore-01779).
        QTimer            mRenderTimer;
        Transform         mTransform;
        MainControlPanel* mControlPanel{nullptr};
        //-------------------------------------------------------------------------------------------------------------- 
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
