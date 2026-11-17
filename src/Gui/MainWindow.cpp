#include "MainWindow.h"
#include "Gui/GpuView.h"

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

    // GpuView ist ein normales QWidget; das native QVulkanWindow steckt darin.
    auto *gpuView = new GpuView(instance, central);
    gpuView->setMinimumSize(800, 600);
    gpuView->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    auto *sidePanel = new QWidget(central);
    sidePanel->setFixedWidth(300);
    sidePanel->setStyleSheet("background-color: #0000ff");

    layout->addWidget(gpuView);
    layout->addWidget(sidePanel);

    setCentralWidget(central);
}
//----------------------------------------------------------------------------------------------------------------------
