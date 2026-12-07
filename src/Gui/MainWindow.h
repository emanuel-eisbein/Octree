#pragma once

#include "Gui/GuiParameter.h"
#include "Gui/MainControlPanel.h"
#include <QMainWindow>
#include <QString>

#include <vector>

class QVulkanInstance;
class QAction;

namespace Gpu
{
    class VulkanEngine;
}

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

        GpuView*      gpuView()      const {return mGpuView;}
        GuiParameter* guiParameter()       {return &mGui;}
        //--------------------------------------------------------------------------------------------------------------

    signals:

        // true = Start, false = Stop. Kommt vom Start/Stop-Button.
        void simulationToggled(bool running);
        void shereScaleChanged();
        //--------------------------------------------------------------------------------------------------------------

        // Datei-Menue. MainApp liest bzw. schreibt die Konfiguration; das
        // Fenster kuemmert sich nur um Dialog und Menuezustand.
        void openConfigurationRequested(const QString& path);
        void saveConfigurationRequested(const QString& path);
        //--------------------------------------------------------------------------------------------------------------

        // Wird vom VulkanWindow ueber GpuView weitergereicht, sobald Device
        // und Engine bereit sind.
        void vulkanIsReady(Gpu::VulkanEngine* engine);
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
        GuiParameter mGui{};
        bool       mSidePanelVisable{true};
        QAction*   mOpenAction{nullptr};
        QAction*   mSaveAction{nullptr};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------
} // namespace Gui -----------------------------------------------------------------------------------------------------
