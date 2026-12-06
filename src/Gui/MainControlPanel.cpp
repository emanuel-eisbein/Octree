
#include "MainControlPanel.h"
#include "Gui/GuiParameter.h"
#include "Gui/Controler/CustomSlider.h"

#include <QCheckBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

#include <atomic>
#include <cassert>
#include <cstdint>
#include <qtmetamacros.h>

namespace Gui { //------------------------------------------------------------------------------------------------------

MainControlPanel::MainControlPanel(GuiParameter* gui, QWidget* parent) : QWidget(parent), mGuiParameter(gui)
{
    using CustomSlider = Controler::CustomSlider;
    assert(gui != nullptr);

    // Atomzahl (unsigned) und mittlere freie Weglaenge. Beide Werte wirken nur
    // beim Initialisieren; eine Aenderung setzt deshalb isInitzialsed zurueck,
    // damit der naechste Start den Zustand neu aufbaut.
    auto* atomCountSpin = new QSpinBox(this);
    atomCountSpin->setRange(1, 10000000);
    atomCountSpin->setSingleStep(1000);
    atomCountSpin->setValue(int(mGuiParameter->simulationParam.nAtoms.load(std::memory_order_relaxed)));

    auto* freeLengthSpin = new QDoubleSpinBox(this);
    freeLengthSpin->setRange(0.001, 1000000.0);
    freeLengthSpin->setDecimals(3);
    freeLengthSpin->setSingleStep(1.0);
    freeLengthSpin->setValue(double(mGuiParameter->simulationParam.freelength.load(std::memory_order_relaxed)));

    connect(atomCountSpin, &QSpinBox::valueChanged, this, [this](int value)
    {
        auto& param = mGuiParameter->simulationParam;
        param.nAtoms.store(unsigned(value), std::memory_order_relaxed);
        param.isInitzialsed.store(false, std::memory_order_release);
    });

    connect(freeLengthSpin, &QDoubleSpinBox::valueChanged, this, [this](double value)
    {
        auto& param = mGuiParameter->simulationParam;
        param.freelength.store(float(value), std::memory_order_relaxed);
        param.isInitzialsed.store(false, std::memory_order_release);
    });

    auto* atomCountGroup = new QWidget(this);
    auto* atomCountLayout = new QVBoxLayout(atomCountGroup);
    atomCountLayout->setContentsMargins(0, 0, 0, 0);
    atomCountLayout->setSpacing(2);
    atomCountLayout->addWidget(new QLabel("Atoms", atomCountGroup));
    atomCountLayout->addWidget(atomCountSpin);

    auto* freeLengthGroup = new QWidget(this);
    auto* freeLengthLayout = new QVBoxLayout(freeLengthGroup);
    freeLengthLayout->setContentsMargins(0, 0, 0, 0);
    freeLengthLayout->setSpacing(2);
    freeLengthLayout->addWidget(new QLabel("Mean free path", freeLengthGroup));
    freeLengthLayout->addWidget(freeLengthSpin);

    auto* parameterRow = new QHBoxLayout();
    parameterRow->addWidget(atomCountGroup);
    parameterRow->addWidget(freeLengthGroup);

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

    // Aufzeichnung: Haken gesetzt = Snapshots auf die Platte schreiben.
    // Default ist aus, passend zu Parameter::outputEnabled.
    mRecordCheckBox = new QCheckBox("Record", this);
    mRecordCheckBox->setChecked(mGuiParameter->simulationParam.outputEnabled.load(std::memory_order_relaxed));

    connect(mRecordCheckBox, &QCheckBox::toggled, this, [this](bool checked)
    {
        auto& param = mGuiParameter->simulationParam;

        if (!checked)
        {
            param.outputEnabled.store(false, std::memory_order_relaxed);
            return;
        }

        // Ausgabeordner erfragen. "~/" aus den Defaults zeigt sonst auf ein
        // literal so benanntes Verzeichnis; als Startordner das Home nehmen.
        QString startDir = QString::fromStdString(param.outputDir);
        if (startDir.isEmpty() || startDir.startsWith('~'))
        {
            startDir = QDir::homePath();
        }

        const QString dir = QFileDialog::getExistingDirectory
        (
            this,
            tr("Select record output folder"),
            startDir,
            QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks
        );

        // Abbruch im Ordnerdialog: Haken zuruecksetzen, ohne erneut toggled()
        // auszuloesen, und die Ausgabe aus lassen.
        if (dir.isEmpty())
        {
            const QSignalBlocker blocker(mRecordCheckBox);
            mRecordCheckBox->setChecked(false);
            param.outputEnabled.store(false, std::memory_order_relaxed);
            return;
        }

        // Frequenz erfragen. Abbrechen liefert ok == false.
        bool ok = false;
        const int frequency = QInputDialog::getInt
        (
            this,
            tr("Write frequency"),
            tr("Steps between two snapshots:"),
            int(param.outputFrequency.load(std::memory_order_relaxed)),
            1,
            1000000,
            1,
            &ok
        );

        // Abbruch im Frequenzdialog: derselbe Rueckweg wie oben.
        if (!ok)
        {
            const QSignalBlocker blocker(mRecordCheckBox);
            mRecordCheckBox->setChecked(false);
            param.outputEnabled.store(false, std::memory_order_relaxed);
            return;
        }

        param.outputDir          = dir.toStdString();
        param.outputFrequency.store(uint32_t(frequency), std::memory_order_relaxed);
        param.outputEnabled.store(true, std::memory_order_relaxed);
    });

    // Der Button ist ein Toggle: gedrueckt = Simulation laeuft, losgelassen =
    // gestoppt. Der Text zeigt jeweils die naechste Aktion.
    connect(mStartButton, &QPushButton::toggled, this, [this, atomCountSpin, freeLengthSpin](bool running)
    {
        mStartButton->setText(running ? "Stop" : "Start");

        // Waehrend die Simulation laeuft, liest der I/O-Thread outputDir und
        // outputFrequency. Die Checkbox bleibt deshalb gesperrt, damit die
        // Dialoge die Strings nicht parallel aendern. Beim Stoppen wird sie
        // erst nach dem Emit wieder freigegeben: Der Slot stoppt Simulator
        // und I/O-Thread synchron, danach ist kein Zugriff mehr offen.
        if (mRecordCheckBox != nullptr && running)
        {
            mRecordCheckBox->setEnabled(false);
        }

        // Atomzahl und freie Weglaenge werden beim Initialisieren gelesen und
        // duerfen waehrend des Laufs nicht geaendert werden.
        atomCountSpin->setEnabled(!running);
        freeLengthSpin->setEnabled(!running);

        emit simulationToggled(running);

        if (mRecordCheckBox != nullptr && !running)
        {
            mRecordCheckBox->setEnabled(true);
        }
    });

    auto* buttonRow = new QHBoxLayout();
    buttonRow->addWidget(mRecordCheckBox);
    buttonRow->addWidget(mStartButton);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);
    layout->addLayout(parameterRow);
    layout->addWidget(spherScaleW);
    layout->addLayout(buttonRow);
    layout->addStretch();
}
//----------------------------------------------------------------------------------------------------------------------

MainControlPanel::~MainControlPanel()
{
    if(mRecordCheckBox != nullptr)
    {
        delete mRecordCheckBox;
        mRecordCheckBox = nullptr;
    }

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
