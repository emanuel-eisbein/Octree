#include <QApplication>
#include <QVulkanWindow>
#include <QVulkanInstance>

#include "Gui/MainWindow.h"
#include "Gpu/VulkanEngin.h"

using namespace Gui;

int main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "xcb");

    QApplication app(argc, argv);

    Gpu::VulkanEngin engine;

    Gui::MainWindow window(&engine);
    window.show();

    return app.exec();
}
