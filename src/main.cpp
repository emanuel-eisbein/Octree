#include "Gui/MainWindow.h"

#include <QApplication>
#include <QVulkanInstance>
#include <QtGui/qtguiglobal.h>

// Qt kann ohne Vulkan-Unterstuetzung gebaut sein. Dann fehlen QVulkanInstance
// und QVulkanWindow komplett (QT_CONFIG(vulkan) ist 0). Besonders auf macOS
// passiert das leicht: Die offiziellen Installer-Binaries bringen kein Vulkan
// mit, weil es dort nur ueber MoltenVK laeuft. Lieber hier mit einer klaren
// Meldung abbrechen als spaeter mit "unbekannter Typ" im Quelltext.
#if !QT_CONFIG(vulkan)
#  error "This Qt build has no Vulkan support. Use a Qt build with Vulkan enabled (on macOS e.g. Homebrew's qtbase), not the official Qt installer binaries."
#endif

namespace
{
// Qt bringt keinen eigenen Vulkan-Loader mit, sondern laedt die
// Implementierung zur Laufzeit. Unter Linux/Windows ist das der System-Loader.
// Unter macOS ist es MoltenVK, das Vulkan nach Metal uebersetzt. CMake hat den
// Pfad beim Konfigurieren gesucht (VULKAN_MOLTENVK) und als String-Makro
// hinterlegt. Eine bereits gesetzte Umgebungsvariable respektieren wir, damit
// man ohne Neubau z. B. gegen ein LunarG-SDK oder eine andere MoltenVK-Version
// testen kann.
void setupVulkanBackend()
{
#ifdef VULKAN_MOLTENVK_LIBRARY
    if (qEnvironmentVariableIsEmpty("QT_VULKAN_LIB"))
        qputenv("QT_VULKAN_LIB", QByteArrayLiteral(VULKAN_MOLTENVK_LIBRARY));
#endif
}
} // namespace ---------------------------------------------------------------------------------------------------------

int main(int argc, char* argv[])
{
#if defined(Q_OS_LINUX)
    // Native Wayland kann keine fremden Oberflaechen einbetten
    // (QWidget::createWindowContainer) -> ueber X11/XWayland laufen.
    // macOS und Windows kennen diese Einschraenkung nicht.
    qputenv("QT_QPA_PLATFORM", "xcb");
#endif

    // Muss vor QVulkanInstance::create() laufen, weil Qt die Bibliothek erst
    // dann laedt.
    setupVulkanBackend();

    QApplication app(argc, argv);

    // Die Instance muss alle Fenster ueberleben: hier vor MainWindow anlegen,
    // dadurch wird sie nach dem Fenster zerstoert.
    QVulkanInstance instance;

    // Muss zur Shader-Kompilierung passen (glslc --target-env=vulkan1.2).
    instance.setApiVersion(QVersionNumber(1, 2));

    // Validation-Layer nur aktivieren, wenn er installiert ist. Auf macOS
    // fehlt er meist komplett; die Abfrage verhindert dann nur eine Warnung.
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
