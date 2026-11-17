#include "VulkanWindow.h"
#include "Gpu/VulkanRenderer.h"

using namespace Gpu;

VulkanWindow::VulkanWindow()
{
#if defined(Q_OS_MACOS)
    // MoltenVK meldet das Geraet als "Portability"-Implementierung und bietet
    // die Device-Extension VK_KHR_portability_subset an. Laut Spezifikation
    // MUSS eine Anwendung sie aktivieren, wenn sie vorhanden ist. Qt 6.8 fuegt
    // sie nicht von selbst hinzu, deshalb fordern wir sie hier an - im
    // Konstruktor, also vor der Initialisierung des Fensters. Nicht
    // unterstuetzte Extensions filtert QVulkanWindow selbst heraus; unter
    // Linux koennte man den Aufruf also gefahrlos stehen lassen.
    setDeviceExtensions({ QByteArrayLiteral("VK_KHR_portability_subset") });
#endif
}
//----------------------------------------------------------------------------------------------------------------------

QVulkanWindowRenderer* VulkanWindow::createRenderer()
{
    return new VulkanRenderer(this);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanWindow::resizeEvent(QResizeEvent* event)
{
    // Die Swapchain wird bewusst NICHT hier neu gebaut: QVulkanWindow erledigt
    // das beim Start des naechsten Frames, wenn swapChainImageSize() nicht mehr
    // zur Fenstergroesse passt. Hier nur den Frame sofort anstossen, damit beim
    // Ziehen kein veraltetes Bild stehen bleibt.
    QVulkanWindow::resizeEvent(event);
    requestUpdate();
}
//----------------------------------------------------------------------------------------------------------------------
