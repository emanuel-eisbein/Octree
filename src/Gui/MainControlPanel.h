#pragma once

#include <QElapsedTimer>
#include <QWidget>

class QCheckBox;
class QDoubleSpinBox;
class QPushButton;
class QTimer;

namespace Gui {

class GuiParameter;

// Widget, das ein QVulkanWindow einbettet.
//
// Das QVulkanWindow ist ein natives Fenster (QWindow) und kann nicht direkt in
// ein Widget-Layout gehaengt werden - dafuer braucht es einen Window-Container.
// Nach aussen ist GpuView ein ganz normales QWidget.
class MainControlPanel : public QWidget
{
    Q_OBJECT

    public:

        explicit MainControlPanel(GuiParameter* gui, QWidget* parent = nullptr);
        ~MainControlPanel();
        MainControlPanel(const MainControlPanel&) = delete;
        MainControlPanel(MainControlPanel&&) = delete;
        MainControlPanel& operator = (const MainControlPanel&) = delete;
        MainControlPanel& operator = (MainControlPanel&&) = delete;
        //--------------------------------------------------------------------------------------------------------------

        GuiParameter* guiParameter() {return mGuiParameter;}
        void update();
        //--------------------------------------------------------------------------------------------------------------

    signals:

        // true = Start, false = Stop. Kommt vom Start/Stop-Button.
        void simulationToggled(bool running);
        void shereScaleChanged(float scale);
        //--------------------------------------------------------------------------------------------------------------

    private:

        // Uebernimmt die aktuelle Simulator-Schrittweite in den Slider.
        void syncTimestepFromSimulator();
        //--------------------------------------------------------------------------------------------------------------

        GuiParameter*    mGuiParameter{nullptr};
        QPushButton*     mStartButton{nullptr};
        QCheckBox*       mRecordCheckBox{nullptr};
        QDoubleSpinBox*  mDtSpin{nullptr};
        QTimer*          mDtSyncTimer{nullptr};
        bool             mSyncingDt{false};
        QElapsedTimer    mDtUserChange;
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gui -----------------------------------------------------------------------------------------------------
