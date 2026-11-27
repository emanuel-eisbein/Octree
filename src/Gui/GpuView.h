#pragma once

#include <QWidget>

class QVulkanInstance;

namespace Gpu
{
    class VulkanEngine;
}

namespace Gui {

class VulkanWindow;
class MainControlPanel;
class MainWindow;

// Widget, das ein QVulkanWindow einbettet.
//
// Das QVulkanWindow ist ein natives Fenster (QWindow) und kann nicht direkt in
// ein Widget-Layout gehaengt werden - dafuer braucht es einen Window-Container.
// Nach aussen ist GpuView ein ganz normales QWidget.
class GpuView : public QWidget
{
    Q_OBJECT

    public:

        // controlPanel wird an das VulkanWindow weitergereicht; es muss laenger
        // leben als das Fenster (in MainWindow ist das der Fall).
        explicit GpuView
        (
            QVulkanInstance*  instance,
            MainWindow*       mainWindow,
            QWidget*          parent = nullptr
        );
        ~GpuView();
        GpuView(const GpuView&) = delete;
        GpuView(GpuView&&) = delete;
        GpuView& operator = (const GpuView&) = delete;
        GpuView& operator = (GpuView&&) = delete;
        //--------------------------------------------------------------------------------------------------------------

        VulkanWindow* vulkanWindow() const { return mVulkanWindow; }
        //--------------------------------------------------------------------------------------------------------------

    signals:

        // Wird vom eingebetteten VulkanWindow weitergereicht, sobald Device
        // und Engine bereit sind.
        void vulkanIsReady(Gpu::VulkanEngine* engine);
        //--------------------------------------------------------------------------------------------------------------

    private:

        VulkanWindow* mVulkanWindow{nullptr};
        MainWindow*   mMainWindow{nullptr};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gui -----------------------------------------------------------------------------------------------------
