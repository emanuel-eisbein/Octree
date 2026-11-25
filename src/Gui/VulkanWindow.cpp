#include "VulkanWindow.h"

#include "Gui/MainWindow.h"
#include "Gui/GuiParameter.h"
#include "Gpu/Rendering/VulkanRenderer.h"
#include "Gpu/VulkanEngine.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Graphics/RenderObject.h"
#include "Graphics/Scene.h"
#include "Math/Math.h"

#include <QMouseEvent>
#include <QWheelEvent>
#include <QResizeEvent>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <memory>


using namespace Gui;

VulkanWindow::VulkanWindow(MainWindow* mainWindow) : mMainWindow(mainWindow)
{
    // Qt legt beim Erzeugen des Devices von sich aus nur die Graphics-Queue
    // an. Der Modifier laeuft genau zwischen "Queue-Familie waehlen" und
    // vkCreateDevice, deshalb ist graphicsQueueFamilyIndex() dort bereits
    // gueltig. Er haengt die Compute-Familie an die Device-Queue-Create-Infos.
    setQueueCreateInfoModifier
    (
        [this]
        (
            const VkQueueFamilyProperties*  queueFamilies,
            uint32_t                        queueFamilyCount,
            QList<VkDeviceQueueCreateInfo>& createInfos
        )
        {
            requestComputeQueue(queueFamilies, queueFamilyCount, createInfos);
        }
    );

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

    connect(mMainWindow, &MainWindow::simulationToggled, this, [this](bool running)
    {
        startStopSimulation(running);
    });
}
//----------------------------------------------------------------------------------------------------------------------

VulkanWindow::~VulkanWindow()
{
    // Die Simulation benutzt Vulkan-Handles aus dem Engine und muss deshalb
    // vor dem Engine-Destruktor gestoppt und zerstoert werden.
    if (mSimulation != nullptr)
    {
        mSimulation->stop();
        mSimulation.reset(nullptr);
    }

    mEngine.reset(nullptr);

    //qt is the owner of mRenderer
    mRenderTimer.stop();
}
//----------------------------------------------------------------------------------------------------------------------

bool VulkanWindow::initEngine()
{
    const std::string shaderDir = QCoreApplication::applicationDirPath().toStdString() + "/shaders/";

    VkQueue computeQueue = VK_NULL_HANDLE;

    if (mHasComputeQueue)
    {
        vkGetDeviceQueue
        (
            device(),
            mComputeQueueFamilyIndex,
            mComputeQueueIndex,
            &computeQueue
        );
    }

    mEngine = std::make_unique<Gpu::VulkanEngine>
    (
        device(),
        physicalDevice(),
        graphicsCommandPool(),
        graphicsQueue(),
        graphicsQueueFamilyIndex(),
        computeQueue,
        mComputeQueueFamilyIndex,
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

    // Compute-Simulation: eigene Queue, eigener Thread. init() legt die
    // Vulkan-Ressourcen hier auf dem GUI-Thread an; erst start() startet den
    // Worker.
    assert(mMainWindow != nullptr);
    mSimulation = std::make_unique<Simulation::Simulatior>(&mMainWindow->guiParameter()->simulationParam, mEngine.get());

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanWindow::releaseEngine()
{
    // Erst den Simulation-Thread anhalten und ihre Vulkan-Ressourcen
    // freigeben, dann Scene und Engine.
    if (mSimulation != nullptr)
    {
        mSimulation->stop();
        mSimulation.reset(nullptr);
    }

    if (mScene != nullptr)
    {
        for (auto& o : mScene->objects) 
        {
            o.reset(nullptr);
        }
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
    const float delta  = -event->angleDelta().y() * M_PI * 0.025 / 120;
    const float aspect = (size.height() > 0) ? float(size.width()) / float(size.height()): 1.0f;

    mFovy = std::clamp(mFovy + delta, 0.01f, M_PIf -0.01f);

    mTransform.setPerspective(mFovy, aspect, 0.1f, 100.f);
    if (mScene != nullptr) mScene->perspectivView = mTransform.projectionMatrix() * mTransform.viewMatrix();

    QVulkanWindow::wheelEvent(event);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanWindow::requestComputeQueue
(
    const VkQueueFamilyProperties*  queueFamilies,
    uint32_t                        queueFamilyCount,
    QList<VkDeviceQueueCreateInfo>& createInfos
)
{
    if (queueFamilies == nullptr || queueFamilyCount == 0)
    {
        return;
    }

    // VkDeviceQueueCreateInfo speichert nur einen Zeiger auf die Priorities.
    // Die Arrays muessen deshalb bis vkCreateDevice gueltig bleiben; statische
    // Speicherdauer ist hier die einfachste Loesung.
    static const float kSinglePriority      = 1.0f;
    static const float kDoublePriority[2]   = { 1.0f, 1.0f };

    const uint32_t graphicsFamily = graphicsQueueFamilyIndex();
    int32_t        chosenFamily   = -1;

    // 1. Bevorzugt eine reine Compute-Familie (COMPUTE ohne GRAPHICS). Sie
    //    teilt sich keine Hardware mit dem Rendering.
    for (uint32_t i = 0; i < queueFamilyCount; ++i)
    {
        const VkQueueFamilyProperties& family = queueFamilies[i];

        const bool hasCompute  = (family.queueFlags & VK_QUEUE_COMPUTE_BIT)  != 0;
        const bool hasGraphics = (family.queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;

        if (hasCompute && !hasGraphics && family.queueCount > 0)
        {
            chosenFamily = int32_t(i);
            break;
        }
    }

    // 2. Sonst jede andere Familie, die Compute kann.
    if (chosenFamily < 0)
    {
        for (uint32_t i = 0; i < queueFamilyCount; ++i)
        {
            if (i == graphicsFamily) continue;

            const VkQueueFamilyProperties& family = queueFamilies[i];
            const bool hasCompute = (family.queueFlags & VK_QUEUE_COMPUTE_BIT) != 0;

            if (hasCompute && family.queueCount > 0)
            {
                chosenFamily = int32_t(i);
                break;
            }
        }
    }

    // 3. Notfall: die Graphics-Familie, sofern sie eine zweite Queue hat.
    const bool useSecondGraphicsQueue =
        (chosenFamily < 0) &&
        (graphicsFamily < queueFamilyCount) &&
        (queueFamilies[graphicsFamily].queueCount >= 2);

    if (useSecondGraphicsQueue)
    {
        chosenFamily = int32_t(graphicsFamily);
    }

    if (chosenFamily < 0)
    {
        fprintf(stderr, "VulkanWindow: no compute queue available\n");
        return;
    }

    mComputeQueueFamilyIndex = uint32_t(chosenFamily);
    mHasComputeQueue         = true;

    // Qt hat fuer die Graphics-Familie schon einen Eintrag angelegt. Pro
    // Familie ist nur ein Eintrag erlaubt, deshalb wird dieser im Notfall
    // erweitert statt einen zweiten anzuhängen.
    if (useSecondGraphicsQueue)
    {
        mComputeQueueIndex = 1;

        for (VkDeviceQueueCreateInfo& info : createInfos)
        {
            if (info.queueFamilyIndex == graphicsFamily)
            {
                info.queueCount       = 2;
                info.pQueuePriorities = kDoublePriority;

                fprintf
                (
                    stderr,
                    "VulkanWindow: compute queue = graphics family %u, queue 1\n",
                    graphicsFamily
                );
                return;
            }
        }

        // Sollte nicht vorkommen; zur Sicherheit selbst anlegen.
        VkDeviceQueueCreateInfo info = {};
        info.sType            = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        info.queueFamilyIndex = graphicsFamily;
        info.queueCount       = 2;
        info.pQueuePriorities = kDoublePriority;
        createInfos.append(info);

        return;
    }

    mComputeQueueIndex = 0;

    VkDeviceQueueCreateInfo info = {};
    info.sType            = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    info.queueFamilyIndex = mComputeQueueFamilyIndex;
    info.queueCount       = 1;
    info.pQueuePriorities = &kSinglePriority;

    createInfos.append(info);

    fprintf
    (
        stdout,
        "VulkanWindow: compute queue = family %u, queue %u\n",
        mComputeQueueFamilyIndex, mComputeQueueIndex
    );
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
    mScene->light = &mMainWindow->guiParameter()->lightParam;

    unsigned push[2];
    push[0] = sizeof(Math::mat4) * 2;
    push[1] = sizeof(Scene::Light);

    mScene->pipeline = mEngine->pipelineFactory()->createRenderPipeline
    (
        mEngine->renderShaderDir(),
        mEngine->renderPass(),
        mEngine->sampleCountFlagBits(),
        descriptor.vertexType,
        push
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

void VulkanWindow::startStopSimulation(bool running)
{
    if (running) 
    {
        mSimulation->stop();
    }
    else 
    {
        mSimulation->start();
    }
}
//----------------------------------------------------------------------------------------------------------------------

