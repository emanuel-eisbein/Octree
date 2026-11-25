
#include "MainControlPanel.h"
#include "Gui/GuiParameter.h"

#include <QVBoxLayout>
#include <QPushButton>

#include <atomic>

namespace Gui { //------------------------------------------------------------------------------------------------------

MainControlPanel::MainControlPanel(GuiParameter* gui, QWidget* parent) : QWidget(parent), mGuiParameter(gui)
{
    mStartButton = new QPushButton(this);
    mStartButton->setText("Start");
    mStartButton->setCheckable(true);

    // Der Button ist ein Toggle: gedrueckt = Simulation laeuft, losgelassen =
    // gestoppt. Der Text zeigt jeweils die naechste Aktion.
    connect(mStartButton, &QPushButton::toggled, this, [this](bool running)
    {
        mStartButton->setText(running ? "Stop" : "Start");
        emit simulationToggled(!running);
    });

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);
    layout->addStretch();
    layout->addWidget(mStartButton);
}
//----------------------------------------------------------------------------------------------------------------------

MainControlPanel::~MainControlPanel()
{
    if(mStartButton != nullptr)
    {
        delete mStartButton;
        mStartButton = nullptr;
    }
}
//----------------------------------------------------------------------------------------------------------------------

void MainControlPanel::update()
{
    bool isRunning = mGuiParameter->simulationParam.isRunning.load(std::memory_order_release);
    if(isRunning)
    {
        mStartButton->setText("Stop");
    }
    else 
    {
        mStartButton->setText("Start");
    }
}
//----------------------------------------------------------------------------------------------------------------------


} // namespace Gui -----------------------------------------------------------------------------------------------------
