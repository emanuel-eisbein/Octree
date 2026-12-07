#pragma once

#include "Gui/Controler/TransformController.h"

#include <QVulkanWindow>
#include <QTimer>

#include <cmath>
#include <memory>
#include <mutex>
#include <functional>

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

class MainWindow;

// QVulkanWindow-Subklasse: liefert den Renderer und stoesst beim Resize nur den
// naechsten Frame an. Swapchain, Present und das Neubauen der Swapchain bei
// Groessenaenderung erledigt QVulkanWindow selbst.
//
// Die Szenen werden nicht mehr hier gebaut. Sobald Device und Engine bereit
// sind, meldet das Fenster vulkanIsReady(); MainApp erzeugt dann Default- und
// Simulationsszene und meldet ueber setScene() immer die Szene, die gerade
// gezeichnet werden soll. Bis die Simulation ihre Instanzdaten veroeffentlicht
// hat, ist das die Default-Szene (eine einzelne Kugel).
class VulkanWindow : public QVulkanWindow
{
    Q_OBJECT

    using Renderer  = Gpu::Rendering::VulkanRenderer;
    using EnginePtr = std::unique_ptr<Gpu::VulkanEngine>;
    using Scene     = Graphics::Scene;
    using Transform = Gui::Controler::TransformController;
    using Callback  = std::function<void()>;
    
    public:

        VulkanWindow(MainWindow* mainwindow);
        ~VulkanWindow();
        //-------------------------------------------------------------------------------------------------------------- 
 
        bool initEngine();
        void releaseEngine();
        //-------------------------------------------------------------------------------------------------------------- 
        
        const auto* engine() const {return mEngine.get();}
        std::mutex& graphicsQueueMutex();
        //-------------------------------------------------------------------------------------------------------------- 

        // Meldet die aktuell zu zeichnende Szene. Das Fenster besitzt sie
        // nicht; sie muss vor dem Fenster (bzw. vor der Engine) zerstoert
        // werden. nullptr ist erlaubt und schaltet die Szene ab.
        void setScene(Scene* scene, Callback callback = nullptr);
        //-------------------------------------------------------------------------------------------------------------- 

        // Loest die Szenen-Zeiger und meldet, dass Device und Engine gleich
        // abgebaut werden. Der Renderer ruft das vor releaseEngine() auf;
        // MainApp gibt daraufhin Simulator und Szenen frei.
        void prepareForDeviceRelease();
        //-------------------------------------------------------------------------------------------------------------- 

    signals:

        // Device und VulkanEngine sind bereit. Der Zeiger bleibt gueltig,
        // solange das Fenster lebt.
        void vulkanIsReady(Gpu::VulkanEngine* engine);
        //-------------------------------------------------------------------------------------------------------------- 

        // Engine und Device werden gleich zerstoert. Empfaenger muessen jetzt
        // alle GPU-Ressourcen freigeben, die nicht der Engine gehoeren.
        void vulkanIsAboutToBeReleased();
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

        // Aktualisiert die Projektions-/View-Matrix einer Szene aus der
        // aktuellen Swapchain-Groesse.
        void updatePerspective(Scene* scene);
        //--------------------------------------------------------------------------------------------------------------

        void draw();
        //--------------------------------------------------------------------------------------------------------------

        QPointF     mLastMousePosition;
        float       mFovy{M_PI_4};
        Renderer*   mRenderer{nullptr};
        EnginePtr   mEngine{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        // Von requestComputeQueue() gesetzt. Die Compute-Queue wird in
        // initEngine() mit vkGetDeviceQueue() abgeholt.
        bool         mHasComputeQueue{false};
        uint32_t     mComputeQueueFamilyIndex{0};
        uint32_t     mComputeQueueIndex{0};
        //--------------------------------------------------------------------------------------------------------------

        // Nicht besitzender Zeiger auf die Szene, die MainApp gerade zeichnen
        // moechte. Der Wechsel zwischen Default- und Simulationsszene passiert
        // in MainApp.
        Scene*      mScene{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        // QVulkanWindow zeichnet nur auf Anfrage. Waehrend des Ziehens soll
        // das Bild der Maus folgen, also wird mit fester Rate neu gezeichnet.
        // Der Timer entkoppelt die hohe Maus-Event-Rate von der Bildrate:
        // Ein requestUpdate() pro Maus-Event wuerde viele Frames ohne Pause
        // hintereinander starten, bevor die GPU den Frame-Slot freigegeben hat
        // (Validierungswarnung VUID-vkAcquireNextImageKHR-semaphore-01779).
        QTimer            mRenderTimer;
        Transform         mTransform;
        MainWindow*       mMainWindow{nullptr};
        Callback          mStartRendering;
        //-------------------------------------------------------------------------------------------------------------- 
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gui -----------------------------------------------------------------------------------------------------
