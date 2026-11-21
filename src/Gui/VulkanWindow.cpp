#include "VulkanWindow.h"
#include "Gpu/Rendering/VulkanRenderer.h"

#include <QMouseEvent>
#include <QResizeEvent>

using namespace Gui;

VulkanWindow::VulkanWindow()
{
}
//----------------------------------------------------------------------------------------------------------------------

VulkanWindow::~VulkanWindow()
{
    //if(mRenderer != nullptr)
    //{
    //    delete mRenderer;
    //    mRenderer = nullptr;
    //}
}
//----------------------------------------------------------------------------------------------------------------------

QVulkanWindowRenderer* VulkanWindow::createRenderer()
{
    mRenderer = new ::Gpu::Rendering::VulkanRenderer(this);
    return mRenderer;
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

void VulkanWindow::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
    {
        mLastMousePosition = event->position();
    }

    QVulkanWindow::mousePressEvent(event);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanWindow::mouseReleaseEvent(QMouseEvent* event)
{
    QVulkanWindow::mouseReleaseEvent(event);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanWindow::mouseMoveEvent(QMouseEvent* event)
{
    if (event->buttons() & Qt::LeftButton)
    {
        const QPointF currentPosition = event->position();
        const QPointF delta = currentPosition - mLastMousePosition;
        const bool    controlPressed = (event->modifiers() & Qt::ControlModifier);
        
        mLastMousePosition = currentPosition;

        if (mRenderer != nullptr) 
        {
            // Setzt die Matrizen und merkt sich, dass neu gezeichnet werden
            // muss. Den requestUpdate() macht der Renderer selbst am Ende von
            // startNextFrame(), also erst nach frameReady(). Waehrend eines
            // laufenden Frames darf kein neuer angefordert werden, sonst
            // beschwert sich die Vulkan-Validierung ueber die Bild-Semaphore
            // (VUID-vkAcquireNextImageKHR-semaphore-01779).
            mRenderer->mouseDragged(delta.x(), delta.y(), controlPressed);
        }
    }

    QVulkanWindow::mouseMoveEvent(event);
}
//----------------------------------------------------------------------------------------------------------------------
