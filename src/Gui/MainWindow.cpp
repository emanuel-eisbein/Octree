
#include "MainWindow.h"

#include "Gui/GpuView/GpuView.h"
#include "Gui/SidePanel/SidePanel.h"
#include "Gpu/VulkanEngin.h"

#include <QWidget>
#include <QHBoxLayout>
#include <QVulkanWindow>

using namespace Gui;

MainWindow::MainWindow(Gpu::VulkanEngin* engine, QWidget* parent): QMainWindow(parent)
{
    QHBoxLayout* layout = new QHBoxLayout;

    mGpuView = new GpuView(engine);
    //mGpuView->setStyleSheet("background-color: red;");

    layout->addWidget(mGpuView);

    mSidePanel = new SidePanel;
    mSidePanel->setStyleSheet("background-color: blue;");

    layout->addWidget(mSidePanel);

    // Set layout in QWidget
    QWidget *window = new QWidget();
    window->setLayout(layout);

    // Set QWidget as the central layout of the main window
    setCentralWidget(window);

    resize(1100, 600);
}
//----------------------------------------------------------------------------------------------------------------------


