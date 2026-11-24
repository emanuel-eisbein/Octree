#pragma once

#include <QMainWindow>
#include <qwidget.h>
#include <vector>

class QVulkanInstance;

namespace Gui {

class GpuView;

class MainWindow : public QMainWindow
{
    Q_OBJECT

    using SidePanels = std::vector<QWidget*>;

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
        //--------------------------------------------------------------------------------------------------------------

    private:

        enum class SidePanelType
        {
            MainControl,
            LightControl
        };
        //--------------------------------------------------------------------------------------------------------------

        void selectSidePanel(QAction* action);
        void buildMenue();
        //--------------------------------------------------------------------------------------------------------------

        GpuView*   mGpuView{nullptr};
        QWidget*   mCurrendPannel{nullptr};
        QLayout*   mMainLayout{nullptr};
        SidePanels mSidePanels;
        bool       mSidePanelVisable{true};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------
} // namespace Gui -----------------------------------------------------------------------------------------------------
