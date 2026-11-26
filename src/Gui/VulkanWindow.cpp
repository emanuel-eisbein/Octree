#include "VulkanWindow.h"

#include "Gui/MainWindow.h"
#include "Gui/GuiParameter.h"
#include "Gpu/Rendering/VulkanRenderer.h"
#include "Gpu/VulkanEngine.h"
#include "Gpu/BufferFactory.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Graphics/RenderObject.h"
#include "Graphics/Scene.h"
#include "Math/Math.h"
#include "Simulation/Structures.h"

#include <QMouseEvent>
#include <QWheelEvent>
#include <QResizeEvent>
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <vector>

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
    mRenderTimer.stop();

    // Die Simulation benutzt Vulkan-Handles aus dem Engine und muss deshalb
    // vor dem Engine-Destruktor gestoppt und zerstoert werden. releaseEngine()
    // raeumt Simulation, Scene (inkl. Instanz-Buffer) und Engine in der
    // richtigen Reihenfolge ab.
    releaseEngine();

    //qt is the owner of mRenderer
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

    fprintf
    (
        stdout,
        "VulkanWindow: MSAA sample count = %u\n",
        uint32_t(sampleCountFlagBits())
    );

    buildScene();

    // Compute-Simulation: eigene Queue, eigener Thread. Die Pipeline wird hier
    // auf dem GUI-Thread angelegt; erst start() startet den Worker. Der
    // Instanz-Buffer gehoert der Scene und wird nur als Handle uebergeben.
    assert(mMainWindow != nullptr);
    assert(mScene != nullptr);

    mSimulation = std::make_unique<Simulation::Simulator>
    (
        &mMainWindow->guiParameter()->simulationParam,
        mEngine.get(),
        mScene->instances
    );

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

        // Der Instanz-Buffer gehoert der Scene und wurde nicht ueber ein
        // RenderObject freigegeben. Er muss weg, solange Device und Factory
        // noch leben.
        if (mEngine != nullptr && mEngine->isValid() && mEngine->bufferFactory() != nullptr)
        {
            mEngine->bufferFactory()->destroyBuffer(&mScene->instances);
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
        mTransform.rotY(delta.x() * 0.01f / M_PI);
        mTransform.rotX(delta.y() * 0.01f / M_PI);
    }

    if (event->buttons() & Qt::RightButton)
    {
        mTransform.rotZ(delta.x() * 0.01f / M_PI);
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
    const float delta  = -event->angleDelta().y() * M_PI * 0.01 / 120;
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

    // Transfer-Queue pruefen: Eine eigene Queue lohnt sich nur, wenn es eine
    // reine Transfer-Familie gibt und waehrend des Renderns asynchron
    // hochgeladen wird. Hier passiert das nur bei der Initialisierung, und die
    // vorhandenen Familien koennen bereits TRANSFER. Deshalb wird keine
    // dritte Queue angefordert; die Meldung haelt die Entscheidung sichtbar.
    bool     hasDedicatedTransferFamily = false;
    uint32_t transferFamily             = 0;

    for (uint32_t i = 0; i < queueFamilyCount; ++i)
    {
        const VkQueueFamilyProperties& family = queueFamilies[i];
        const bool transferOnly =
            ((family.queueFlags & VK_QUEUE_TRANSFER_BIT) != 0) &&
            ((family.queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0) &&
            ((family.queueFlags & VK_QUEUE_COMPUTE_BIT) == 0);

        if (transferOnly && family.queueCount > 0)
        {
            hasDedicatedTransferFamily = true;
            transferFamily             = i;
            break;
        }
    }

    if (hasDedicatedTransferFamily)
    {
        fprintf
        (
            stdout,
            "VulkanWindow: dedicated transfer family %u available, not requested (no asynchronous uploads)\n",
            transferFamily
        );
    }
    else
    {
        fprintf
        (
            stdout,
            "VulkanWindow: no dedicated transfer queue family, transfers use graphics/compute queues\n"
        );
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
    
    // Das Mesh bleibt im PN-Format; instanced = true ergaenzt die Pipeline um
    // den Instanz-Buffer (Binding 1) und den Instanz-Shader.
    Graphics::Geometry::GeometryDiscriptor descriptor = {};
    descriptor.meshType    = Graphics::Geometry::GeometryDiscriptor::MeshTyp::SphereMesh;
    descriptor.vertexType  = Graphics::VertexFormat::RenderPNVertex;
    descriptor.texturePath = texturePath.toStdString();
    descriptor.param       = 8;
    descriptor.instanced   = true;

    mScene = std::make_unique<Graphics::Scene>();

    mScene->objects.push_back(mEngine->createRenderObject(descriptor));
    mScene->objects.back()->setObjectMatrix(mTransform.rotMatrix());
    mScene->perspectivView = mTransform.projectionMatrix() * mTransform.viewMatrix();
    mScene->light = &mMainWindow->guiParameter()->lightParam;

    // Instanz-Buffer: ein Output-Eintrag pro Atom. Der Compute-Shader
    // (publish.comp) schreibt hinein, der Renderer liest ihn als Vertex-
    // Buffer mit Instanz-Rate. Compute- und Graphics-Queue benutzen denselben
    // Buffer, deshalb CONCURRENT (kein Ownership-Transfer noetig).
    const uint32_t nAtoms = mMainWindow->guiParameter()->simulationParam.nAtoms.load(std::memory_order_relaxed);

    if (nAtoms == 0)
    {
        throw std::runtime_error("VulkanWindow: the simulation has no atoms");
    }

    const VkDeviceSize instanceSize = VkDeviceSize(nAtoms) * sizeof(Simulation::Output);

    uint32_t instanceFamilies[2] =
    {
        mEngine->graphicsQueueFamilyIndex(),
        mEngine->computeQueueFamilyIndex()
    };

    uint32_t instanceFamilyCount = 0;

    if (mEngine->hasComputeQueue() && instanceFamilies[0] != instanceFamilies[1])
    {
        instanceFamilyCount = 2;
    }

    auto* factory = mEngine->bufferFactory();

    if (!factory->createBuffer
    (
        instanceSize,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
        &mScene->instances,
        nullptr,
        0,
        instanceFamilies,
        instanceFamilyCount
    ))
    {
        throw std::runtime_error("VulkanWindow: could not create the instance buffer");
    }
    
    // Vor dem ersten Publish alle Instanzen auf den Ursprung setzen. Sonst
    // wuerde der Renderer undefinierte Positionsdaten zeichnen. Nach dem
    // Start der Simulation ueberschreibt publish.comp den Inhalt.
    {
        std::vector<Simulation::Output> zeros(nAtoms);
        Gpu::Buffer staging = {};

        if (!factory->createBuffer
        (
            instanceSize,
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &staging,
            zeros.data(),
            instanceSize
        ))
        {
            factory->destroyBuffer(&mScene->instances);
            throw std::runtime_error("VulkanWindow: could not create the instance staging buffer");
        }

        const bool copied = factory->copyBuffer
        (
            staging.buffer,
            mScene->instances.buffer,
            instanceSize,
            VK_PIPELINE_STAGE_HOST_BIT,
            VK_ACCESS_HOST_WRITE_BIT,
            VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
            VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT,
            mEngine->graphicsQueue(),
            mEngine->graphicsQueueFamilyIndex()
        );

        factory->destroyBuffer(&staging);

        if (!copied)
        {
            factory->destroyBuffer(&mScene->instances);
            throw std::runtime_error("VulkanWindow: could not clear the instance buffer");
        }
    }

    mScene->instanceCount = nAtoms;

    // Push-Constants: pv (0), model (64), Licht (128..207), scale (208).
    // Der Vertex-Range reicht bis 212, weil scale hinter dem Fragment-Block
    // liegt; der Fragment-Block bleibt dadurch 16-Byte-aligned (kein Padding).
    const uint32_t matrixBytes = sizeof(Math::mat4) * 2;   // 128
    const uint32_t lightBytes  = sizeof(Scene::Light);     // 80

    unsigned push[2];
    push[0] = matrixBytes + lightBytes + sizeof(float);    // 212
    push[1] = lightBytes;                                  // 80

    mScene->pipeline = mEngine->pipelineFactory()->createRenderPipeline
    (
        mEngine->renderShaderDir(),
        mEngine->renderPass(),
        mEngine->sampleCountFlagBits(),
        descriptor.vertexType,
        push,
        descriptor.instanced,
        matrixBytes                                        // Fragment-Offset 128
    );

    if (!mScene->pipeline)
    {
        factory->destroyBuffer(&mScene->instances);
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

    if (mSimulation != nullptr && mMainWindow != nullptr)
    {
        auto& simulation = mMainWindow->guiParameter()->simulationParam;

        // Erst wenn publish.comp durchgelaufen ist, stehen gueltige
        // Instanzdaten im Buffer. Vorher bleibt es bei den genullten
        // Eintraegen aus buildScene().
        if (simulation.isInitzialsed.load(std::memory_order_relaxed))
        {
            mScene->instanceCount = simulation.nAtoms.load(std::memory_order_relaxed);
        }

        // Die Atompositionen liegen in einer Box, deren Kantenlaenge von der
        // Teilchenzahl und der freien Weglange abhaengt. Der Faktor bringt die
        // Box in den sichtbaren Bereich um den Ursprung.
        //mScene->instanceScale = 1.f / simulation.freelength.load(std::memory_order_relaxed);
        const auto box     = simulation.box.load(std::memory_order_relaxed);
        const float extent = std::max({ box.x, box.y, box.z });

        mScene->instanceScale = (extent > 0.0f) ? (1.0f / extent) : 1.0f;
    }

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

