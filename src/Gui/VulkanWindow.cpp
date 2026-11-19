#include "VulkanWindow.h"
#include "Gpu/VulkanRenderer.h"

using namespace Gpu;

VulkanWindow::VulkanWindow()
{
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
