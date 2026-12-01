
#include "MainControlPanel.h"
#include "Gui/GuiParameter.h"
#include "Gui/Controler/CustomSlider.h"

#include <QVBoxLayout>
#include <QPushButton>

#include <atomic>
#include <cassert>
#include <qtmetamacros.h>

namespace Gui { //------------------------------------------------------------------------------------------------------

MainControlPanel::MainControlPanel(GuiParameter* gui, QWidget* parent) : QWidget(parent), mGuiParameter(gui)
{
    using CustomSlider = Controler::CustomSlider;
    assert(gui != nullptr);

    auto* spherScaleSpin = new QDoubleSpinBox(parent);
    spherScaleSpin->setRange(0.01, 100.0);
    spherScaleSpin->setValue(mGuiParameter->spherScale);

    auto* spherScaleW = new CustomSlider
    (
        new QLabel("Sphere scale", this),
        spherScaleSpin,
        this
    );

    connect
    (
        spherScaleSpin,
        &QDoubleSpinBox::valueChanged,
        this,
        [this](double value)
        {
            mGuiParameter->spherScale = float(value);
            emit shereScaleChanged(value);
        }
    );

    mStartButton = new QPushButton(this);
    mStartButton->setText("Start");
    mStartButton->setCheckable(true);

    // Der Button ist ein Toggle: gedrueckt = Simulation laeuft, losgelassen =
    // gestoppt. Der Text zeigt jeweils die naechste Aktion.
    connect(mStartButton, &QPushButton::toggled, this, [this](bool running)
    {
        mStartButton->setText(running ? "Stop" : "Start");
        emit simulationToggled(running);
    });

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);
    layout->addWidget(spherScaleW);
    layout->addWidget(mStartButton);
    layout->addStretch();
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
