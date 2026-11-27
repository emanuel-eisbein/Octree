#include "MainApp.h"
#include <QApplication>

// Qt kann ohne Vulkan-Unterstuetzung gebaut sein. Dann fehlen QVulkanInstance
// und QVulkanWindow komplett (QT_CONFIG(vulkan) ist 0). Lieber hier mit einer
// klaren Meldung abbrechen als spaeter mit "unbekannter Typ" im Quelltext.
#if !QT_CONFIG(vulkan)
#  error "This Qt build has no Vulkan support. Use a Qt build with Vulkan enabled."
#endif

int main(int argc, char* argv[])
{
#if defined(Q_OS_LINUX)
    // Native Wayland kann keine fremden Oberflaechen einbetten
    // (QWidget::createWindowContainer) -> ueber X11/XWayland laufen.
    qputenv("QT_QPA_PLATFORM", "xcb");
#endif

    QApplication app(argc, argv);

    MainApp mainApp(&app);
    mainApp.show();

    return app.exec();
}
