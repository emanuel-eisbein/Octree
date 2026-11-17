#pragma once

#include <QWidget>

class QVulkanInstance;

namespace Gpu { class VulkanWindow; }

namespace Gui {

// Widget, das ein QVulkanWindow einbettet.
//
// Das QVulkanWindow ist ein natives Fenster (QWindow) und kann nicht direkt in
// ein Widget-Layout gehaengt werden - dafuer braucht es einen Window-Container.
// Nach aussen ist GpuView ein ganz normales QWidget.
class GpuView : public QWidget
{
    Q_OBJECT

    public:

        explicit GpuView(QVulkanInstance* instance, QWidget* parent = nullptr);
        //--------------------------------------------------------------------------------------------------------------

        Gpu::VulkanWindow* vulkanWindow() const { return mVulkanWindow; }
        //--------------------------------------------------------------------------------------------------------------

    private:

        Gpu::VulkanWindow* mVulkanWindow = nullptr;
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gui -----------------------------------------------------------------------------------------------------
