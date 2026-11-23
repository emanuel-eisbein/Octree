#include "VulkanWindow.h"
#include "Gpu/Rendering/VulkanRenderer.h"
#include "Gpu/VulkanEngine.h"
#include "Graphics/RenderObject.h"
#include "Graphics/Scene.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Math/Math.h"

#include <QMouseEvent>
#include <QWheelEvent>
#include <QResizeEvent>
#include <algorithm>
#include <cmath>
#include <memory>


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
        draw();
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

    buildScene();

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanWindow::releaseEngine()
{
    for (auto& o : mScene->objects) 
    {
        o.reset(nullptr);
    }

    mScene.reset(nullptr);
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
    const QSize size = event->size();
    const float aspect = (size.height() > 0) ? float(size.width()) / float(size.height()): 1.0f;
    mTransform.setPerspective(mFovy, aspect, 0.1f, 100.f);
    if (mScene != nullptr) mScene->perspectivView = mTransform.projectionMatrix() * mTransform.viewMatrix();
    QVulkanWindow::resizeEvent(event);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanWindow::mousePressEvent(QMouseEvent* event)
{
    mLastMousePosition = event->position();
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
    const QPointF currentPosition = event->position();
    const QPointF delta = currentPosition - mLastMousePosition;
    const bool    controlPressed = (event->modifiers() & Qt::ControlModifier);
    mLastMousePosition = currentPosition;

    if (event->buttons() & Qt::LeftButton)
    {
        mTransform.rotY(delta.x() * 0.02f / M_PI);
        mTransform.rotX(delta.y() * 0.02f / M_PI);
    }

    if (event->buttons() & Qt::RightButton)
    {
        mTransform.rotZ(delta.x() * 0.05f / M_PI);
    }

    for (auto &o : mScene->objects) 
    {
        o->setObjectMatrix(mTransform.rotMatrix());
    }

    QVulkanWindow::mouseMoveEvent(event);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanWindow::wheelEvent(QWheelEvent* event)
{
    const QSize size   = swapChainImageSize();
    float delta =  event->angleDelta().y() * M_PI * 0.025 / 120;
    const float aspect = (size.height() > 0) ? float(size.width()) / float(size.height()): 1.0f;

    mFovy = std::clamp(mFovy + delta, 0.01f, M_PIf -0.01f);

    mTransform.setPerspective(mFovy, aspect, 0.1f, 100.f);
    if (mScene != nullptr) mScene->perspectivView = mTransform.projectionMatrix() * mTransform.viewMatrix();

    QVulkanWindow::wheelEvent(event);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanWindow::buildScene()
{
    const auto texturePath = QCoreApplication::applicationDirPath() + QStringLiteral("/resources/checker.png");
    
    const auto descriptor = Graphics::Geometry::GeometryDiscriptor
    {
        Graphics::Geometry::GeometryDiscriptor::MeshTyp::SphereMesh, 
        Graphics::VertexFormat::RenderPNVertex, 
        texturePath.toStdString().c_str(),
        8
    };

    mScene = std::make_unique<Graphics::Scene>();

    mScene->objects.push_back(mEngine->createRenderObject(descriptor));
    mScene->objects.back()->setObjectMatrix(mTransform.rotMatrix());
    mScene->perspectivView = mTransform.projectionMatrix() * mTransform.viewMatrix();

    mScene->pipeline = mEngine->pipelineFactory()->createRenderPipeline
    (
        mEngine->renderShaderDir(),
        mEngine->renderPass(),
        mEngine->sampleCountFlagBits(),
        descriptor.vertexType,
        sizeof(Math::mat4) * 2
    );

    if (!mScene->pipeline)
    {
        throw std::runtime_error
        (
            std::string("Could not create the render pipeline for vertex format %d", int(descriptor.vertexType))
        );
    }
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanWindow::draw()
{
    if(mRenderer == nullptr || mScene == nullptr) return;
    mRenderer->setScene(mScene.get());
    requestUpdate();
}
//----------------------------------------------------------------------------------------------------------------------

