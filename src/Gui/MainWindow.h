#pragma once

#include <QMainWindow>

class QVulkanInstance;

namespace Gui {

class GpuView;
class MainControlPanel;

class MainWindow : public QMainWindow
{
    Q_OBJECT

    public:

        explicit MainWindow(QVulkanInstance* instance, QWidget* parent = nullptr);
        //--------------------------------------------------------------------------------------------------------------

        ~MainWindow();
        //--------------------------------------------------------------------------------------------------------------

        MainWindow(const MainWindow&) = delete;
        MainWindow(MainWindow&&) = delete;
        MainWindow& operator = (const MainWindow&) = delete;
        MainWindow& operator = (MainWindow&&) = delete;
        //--------------------------------------------------------------------------------------------------------------

        GpuView* gpuView() const {return mGpuView;}
        MainControlPanel* mainControlPanel() const {return mMaincontrolPannel;}
        //--------------------------------------------------------------------------------------------------------------

    private:

        GpuView*            mGpuView{nullptr};
        MainControlPanel*   mMaincontrolPannel{nullptr};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------
} // namespace Gui -----------------------------------------------------------------------------------------------------
