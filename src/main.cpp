#include "Gui/MainWindow.h"

#include <QApplication>
#include <QVulkanInstance>
//#include <QtGui/qtguiglobal.h>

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

    // Die Instance muss alle Fenster ueberleben: hier vor MainWindow anlegen,
    // dadurch wird sie nach dem Fenster zerstoert.
    QVulkanInstance instance;

    // Muss zur Shader-Kompilierung passen (glslc --target-env=vulkan1.2).
    instance.setApiVersion(QVersionNumber(1, 2));

    // Validation-Layer nur aktivieren, wenn er installiert ist; sonst meldet
    // Qt beim Erzeugen der Instance nur eine Warnung.
    if (instance.supportedLayers().contains(QByteArrayLiteral("VK_LAYER_KHRONOS_validation")))
    {
        instance.setLayers({ QByteArrayLiteral("VK_LAYER_KHRONOS_validation") });
    }
        
    if (!instance.create())
    {
        qFatal("Could not create the Vulkan instance (error %d)", int(instance.errorCode()));
        exit(-1);
    }

    Gui::MainWindow window(&instance);

    window.show();

    return app.exec();
}
