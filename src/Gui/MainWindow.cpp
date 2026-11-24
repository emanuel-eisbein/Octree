#include "MainWindow.h"
#include "Gui/GpuView.h"
#include "Gui/MainControlPanel.h"

#include <QHBoxLayout>
#include <QWidget>

using namespace Gui;

MainWindow::MainWindow(QVulkanInstance* instance, QWidget *parent) : QMainWindow(parent)
{
    setMinimumSize(QSize(1100, 600));

    auto *central = new QWidget(this);

    auto *layout  = new QHBoxLayout(central);

    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    mMaincontrolPannel = new MainControlPanel(central);
    mMaincontrolPannel->setFixedWidth(300);

    // GpuView ist ein normales QWidget; das native QVulkanWindow steckt darin.
    // Das ControlPanel wird explizit uebergeben - frueher wurde hier der
    // Widget-Parent faelschlich zu MainWindow* gecastet, was zu einem
    // Nullpointer beim Zugriff auf mainControlPanel() fuehrte.
    mGpuView = new GpuView(instance, mMaincontrolPannel, central);
    mGpuView->setMinimumSize(800, 600);
    mGpuView->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    layout->addWidget(mGpuView);
    layout->addWidget(mMaincontrolPannel);

    setCentralWidget(central);
}
//----------------------------------------------------------------------------------------------------------------------

MainWindow::~MainWindow()
{
    if(mGpuView != nullptr)
    {
        delete mGpuView;
        mGpuView = nullptr;
    }

    if(mMaincontrolPannel != nullptr)
    {
        delete mMaincontrolPannel;
        mMaincontrolPannel = nullptr;
    }
}
//----------------------------------------------------------------------------------------------------------------------
