#include <QApplication>

#include "Gui/MainWindow.h"
#include "Gpu/VulkanEngin.h"

using namespace Gui;

int main(int argc, char* argv[])
{
    // make x11
    qputenv("QT_QPA_PLATFORM", "xcb");

    QApplication app(argc, argv);

    Gpu::VulkanEngin engine;

    Gui::MainWindow window(&engine);
    window.show();

    return app.exec();
}
