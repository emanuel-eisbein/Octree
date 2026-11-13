#pragma once

#include <QWidget>
//#include <QVulkanWindow>

namespace Gpu {class VulkanEngin;}

class QVulkanWindow;

namespace Gui {

class GpuView : public QWidget
{
    //public:
    Q_OBJECT

    public:
    
        explicit GpuView(Gpu::VulkanEngin* engine, QWidget* parent = nullptr);
        //--------------------------------------------------------------------------------------------------------------

    private:

        QVulkanWindow* mVulkanWindow;
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace ---------------------------------------------------------------------------------------------------------
