#include "VulkanWindow.h"
#include "Gpu/Rendering/VulkanRenderer.h"
#include "Gpu/VulkanEngine.h"

#include <QMouseEvent>
#include <QResizeEvent>
#include <qtimer.h>

using namespace Gui;

VulkanWindow::VulkanWindow()
{
    // ~60 Hz: fluessig genug beim Ziehen, aber nie mehrere Frames ohne Pause
    // hintereinander. Die Maus-Events selbst loesen kein requestUpdate() aus,
    // sie aktualisieren nur die Matrizen im Renderer.
    mRenderTimer.setInterval(16);
    mRenderTimer.setTimerType(Qt::PreciseTimer);

    connect(&mRenderTimer, &QTimer::timeout, this, [this]
    {
        requestUpdate();
    });

    mRenderTimer.start();
}
//----------------------------------------------------------------------------------------------------------------------

VulkanWindow::~VulkanWindow()
{
    mEngine.reset(nullptr);

    //qt is the owner of mRenderer
    mRenderTimer.stop();
}
//----------------------------------------------------------------------------------------------------------------------

bool VulkanWindow::initEngine()
{
    const std::string shaderDir = QCoreApplication::applicationDirPath().toStdString() + "/shaders/";
    mEngine = std::make_unique<Gpu::VulkanEngine>
    (
        device(),
        physicalDevice(),
        graphicsCommandPool(),
        graphicsQueue(),
        defaultRenderPass(),
        sampleCountFlagBits(),
        shaderDir
    );

    if (!mEngine->isValid()) 
    {
        mEngine.reset(nullptr);
        return false;
    }

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanWindow::releaseEngine()
{
    mEngine.reset(nullptr);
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
    //requestUpdate();
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanWindow::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
    {
        mLastMousePosition = event->position();

        // Ab jetzt bis zum Loslassen regelmaessig neu zeichnen.
        //mRenderTimer.start();
    }

    QVulkanWindow::mousePressEvent(event);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanWindow::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
    {
        //mRenderTimer.stop();

        // Den letzten Stand noch zeichnen: das letzte Maus-Event kann den
        // Timer-Tick knapp verpasst haben.
        //requestUpdate();
    }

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
            // Setzt nur die Matrizen; den Redraw macht der Render-Timer, der
            // beim Druecken der linken Maustaste gestartet wurde.
            mRenderer->mouseDragged(delta.x(), delta.y(), controlPressed);
        }
    }

    QVulkanWindow::mouseMoveEvent(event);
}
//----------------------------------------------------------------------------------------------------------------------
