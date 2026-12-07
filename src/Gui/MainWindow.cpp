#include "MainWindow.h"
#include "Gui/GpuView.h"
#include "Gui/MainControlPanel.h"
#include "Gui/LightView.h"
#include "Gpu/VulkanEngine.h"

#include <QHBoxLayout>
#include <QWidget>
#include <QMenuBar>
#include <QApplication>
#include <QActionGroup>
#include <QAction>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeySequence>
#include <QWindowStateChangeEvent>
#include <QWindow>
#include <qnamespace.h>
#include <qtmetamacros.h>

using namespace Gui;

MainWindow::MainWindow(QVulkanInstance* instance, QWidget *parent) : QMainWindow(parent)
{
    setMinimumSize(QSize(1100, 600));

    auto *central = new QWidget(this);

    auto *layout  = new QHBoxLayout(central);

    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* maincontrolPannel = new MainControlPanel(&mGui, central);
    maincontrolPannel->setFixedWidth(300);
    mSidePanels.push_back(maincontrolPannel);

    // Der Button ist ein Toggle: gedrueckt = Simulation laeuft, losgelassen =
    // gestoppt. Der Text zeigt jeweils die naechste Aktion.
    connect(maincontrolPannel, &MainControlPanel::simulationToggled, this, [this](bool running)
    {
        emit simulationToggled(running);
    });

    connect(maincontrolPannel, &MainControlPanel::shereScaleChanged, this, [this](float scale)
    {
        emit shereScaleChanged();
    });

    auto* ligthControlPannel = new LightView(&mGui.lightParam, this);
    ligthControlPannel->setFixedWidth(300);
    mSidePanels.push_back(ligthControlPannel);

    mCurrendPannel = maincontrolPannel;

    // GpuView ist ein normales QWidget; das native QVulkanWindow steckt darin.
    // Das ControlPanel wird explizit uebergeben - frueher wurde hier der
    // Widget-Parent faelschlich zu MainWindow* gecastet, was zu einem
    // Nullpointer beim Zugriff auf mainControlPanel() fuehrte.
    mGpuView = new GpuView(instance, this, central);
    mGpuView->setMinimumSize(800, 600);
    mGpuView->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    // Signal-Kette: VulkanWindow -> GpuView -> MainWindow -> MainApp.
    connect(mGpuView, &GpuView::vulkanIsReady, this, &MainWindow::vulkanIsReady);

    layout->addWidget(mGpuView);
    layout->addWidget(maincontrolPannel);

    mMainLayout = layout;

    setCentralWidget(central);

    buildMenue();
}
//----------------------------------------------------------------------------------------------------------------------

MainWindow::~MainWindow()
{
    if(mGpuView != nullptr)
    {
        delete mGpuView;
        mGpuView = nullptr;
    }

    for (auto* w: mSidePanels) 
    {
        if(w != nullptr)
        {
            delete w;
            w = nullptr;
        }
    }
    mCurrendPannel = nullptr;
}
//----------------------------------------------------------------------------------------------------------------------

void MainWindow::selectSidePanel(QAction* action)
{
    int id = action->data().toInt();

    mCurrendPannel->hide();
    mMainLayout->removeWidget(mCurrendPannel);
    mCurrendPannel = mSidePanels[id];
    mMainLayout->addWidget(mCurrendPannel);
    mCurrendPannel->setVisible(mSidePanelVisable);
}
//----------------------------------------------------------------------------------------------------------------------

void MainWindow::buildMenue()
{

    auto* fileMenu = menuBar()->addMenu("&File");

    mOpenAction = fileMenu->addAction("&Open...");
    mOpenAction->setShortcut(QKeySequence::Open);

    connect(mOpenAction, &QAction::triggered, this, [this]()
    {
        const QString path = QFileDialog::getOpenFileName
        (
            this,
            "Open configuration",
            QString(),
            "XYZ files (*.xyz);;All files (*)"
        );

        if (!path.isEmpty())
        {
            emit openConfigurationRequested(path);
        }
    });

    mSaveAction = fileMenu->addAction("&Save...");
    mSaveAction->setShortcut(QKeySequence::Save);

    connect(mSaveAction, &QAction::triggered, this, [this]()
    {
        QString path = QFileDialog::getSaveFileName
        (
            this,
            "Save configuration",
            "configuration.xyz",
            "XYZ files (*.xyz);;All files (*)"
        );

        if (path.isEmpty())
        {
            return;
        }

        if (QFileInfo(path).suffix().isEmpty())
        {
            path += ".xyz";
        }

        emit saveConfigurationRequested(path);
    });

    // Beide Dateiaktionen greifen auf den Simulatorzustand zu und sind
    // deshalb nur bei gestoppter Simulation erlaubt.
    connect(this, &MainWindow::simulationToggled, this, [this](bool running)
    {
        if (mOpenAction != nullptr) mOpenAction->setEnabled(!running);
        if (mSaveAction != nullptr) mSaveAction->setEnabled(!running);
    });

    fileMenu->addSeparator();

    auto* quitAction = fileMenu->addAction("&Quit");
    quitAction->setShortcut(QKeySequence::Quit);
    connect(quitAction, &QAction::triggered, qApp, &QApplication::quit);

    auto* viewMenu = menuBar()->addMenu("&View");

    // Fullscreen
    auto* fullscreen = viewMenu->addAction("&Fullscreen");
    fullscreen->setCheckable(true);
    fullscreen->setShortcut(QKeySequence(Qt::Key_F11));

    connect(fullscreen, &QAction::triggered, this,
        [this](bool checked)
        {
            if (checked)    showFullScreen();
            else            showNormal();
        }
    );
    viewMenu->addSeparator();

    auto* showPanelAction = viewMenu->addAction("Show Side Panel");
    showPanelAction->setCheckable(true);
    showPanelAction->setChecked(true);
    showPanelAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Backslash));
    connect(showPanelAction, &QAction::toggled, mCurrendPannel, [this](bool visable)
    {
        mCurrendPannel->setVisible(visable);
        mSidePanelVisable = visable;
    });

    viewMenu->addSeparator();

    // Aktuelles Sidepanel auswählen
    auto* panelGroup = new QActionGroup(viewMenu);
    panelGroup->setExclusive(true);

    auto* mainControlAction = viewMenu->addAction("Main Control");
    mainControlAction->setCheckable(true);
    mainControlAction->setData(static_cast<int>(SidePanelType::MainControl));
    panelGroup->addAction(mainControlAction);
    mainControlAction->setChecked(true);

    auto* lightControlAction = viewMenu->addAction("Ligth Control");
    lightControlAction->setCheckable(true);
    lightControlAction->setData(static_cast<int>(SidePanelType::LightControl));
    panelGroup->addAction(lightControlAction);

    connect(panelGroup, &QActionGroup::triggered, this, 
        [this](QAction* action)
        {
            selectSidePanel(action);
        }
    );
}
//----------------------------------------------------------------------------------------------------------------------
