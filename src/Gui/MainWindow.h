#pragma once

#include <QMainWindow>

namespace Gpu {class VulkanEngin;}

namespace Gui {

class GpuView;
class SidePanel;
//----------------------------------------------------------------------------------------------------------------------

class MainWindow : public QMainWindow
{
    Q_OBJECT

    public:
        
        explicit MainWindow(Gpu::VulkanEngin* engine, QWidget* parent = nullptr);
        //--------------------------------------------------------------------------------------------------------------

    private:
        
        GpuView*   mGpuView   = nullptr;
        SidePanel* mSidePanel = nullptr;
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace ---------------------------------------------------------------------------------------------------------