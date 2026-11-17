#include "Gui/MainWindow.h"

#include <QApplication>
#include <QVulkanInstance>

int main(int argc, char* argv[])
{
    // Native Wayland kann keine fremden Oberflaechen einbetten
    // (QWidget::createWindowContainer) -> ueber X11/XWayland laufen.
    qputenv("QT_QPA_PLATFORM", "xcb");

    QApplication app(argc, argv);

    // Die Instance muss alle Fenster ueberleben: hier vor MainWindow anlegen,
    // dadurch wird sie nach dem Fenster zerstoert.
    QVulkanInstance instance;
    instance.setApiVersion(QVersionNumber(1, 2));

    // Validation-Layer nur aktivieren, wenn er installiert ist.
    if (instance.supportedLayers().contains(QByteArrayLiteral("VK_LAYER_KHRONOS_validation")))
    {
        instance.setLayers({ QByteArrayLiteral("VK_LAYER_KHRONOS_validation") });
    }
        
    if (!instance.create())
    {
        qFatal("Vulkan-Instanz konnte nicht erstellt werden (Fehler %d)", int(instance.errorCode()));
        exit(-1);
    }

    Gui::MainWindow window(&instance);
    window.show();

    return app.exec();
}
