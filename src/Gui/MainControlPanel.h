#pragma once

#include "Simulation/Parameter.h"

#include <QWidget>

class QPushButton;

namespace Gui {

// Widget, das ein QVulkanWindow einbettet.
//
// Das QVulkanWindow ist ein natives Fenster (QWindow) und kann nicht direkt in
// ein Widget-Layout gehaengt werden - dafuer braucht es einen Window-Container.
// Nach aussen ist GpuView ein ganz normales QWidget.
class MainControlPanel : public QWidget
{
    Q_OBJECT

    using SimulationParameter = Simulation::Parameter;

    public:

        explicit MainControlPanel(QWidget* parent = nullptr);
        ~MainControlPanel();
        MainControlPanel(const MainControlPanel&) = delete;
        MainControlPanel(MainControlPanel&&) = delete;
        MainControlPanel& operator = (const MainControlPanel&) = delete;
        MainControlPanel& operator = (MainControlPanel&&) = delete;
        //--------------------------------------------------------------------------------------------------------------

        SimulationParameter* simulationParameter() {return &mSimulationParameter;}
        void update();
        //--------------------------------------------------------------------------------------------------------------

    signals:

        // true = Start, false = Stop. Kommt vom Start/Stop-Button.
        void simulationToggled(bool running);
        //--------------------------------------------------------------------------------------------------------------

    private:

        SimulationParameter mSimulationParameter;
        QPushButton* mStartButton{nullptr};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gui -----------------------------------------------------------------------------------------------------
