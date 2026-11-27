#include "VulkanWindow.h"

#include "Gui/MainWindow.h"
#include "Gui/GuiParameter.h"
#include "Gpu/Rendering/VulkanRenderer.h"
#include "Gpu/VulkanEngine.h"
#include "Graphics/RenderObject.h"
#include "Graphics/Scene.h"
#include "Math/Math.h"

#include <QMouseEvent>
#include <QWheelEvent>
#include <QResizeEvent>
#include <QVulkanFunctions>
#include <algorithm>
#include <atomic>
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

    // Start/Stop der Simulation uebernimmt MainApp: dort lebt der Simulator.
}
//----------------------------------------------------------------------------------------------------------------------

VulkanWindow::~VulkanWindow()
{
    mRenderTimer.stop();

    // Szenen und Simulator gehoeren MainApp. Sie muessen verschwinden, solange
    // Engine und Device noch leben; der Aufruf ist idempotent, falls das
    // Fenster vorher schon geschlossen wurde.
    prepareForDeviceRelease();

    // Qt zerstoert den Renderer erst im Basis-Destruktor. Bis dahin sind die
    // Mitglieder dieses Fensters bereits weg, deshalb loest der Renderer die
    // Rueckverbindung jetzt.
    if (mRenderer != nullptr)
    {
        mRenderer->detachWindow();
    }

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
        // Qt definiert VK_NO_PROTOTYPES; die globalen vk*-Funktionen sind
        // deshalb nicht deklariert. QVulkanInstance liefert die aufgeloesten
        // Funktionszeiger (Device-Funktionen fuer vkGetDeviceQueue).
        vulkanInstance()->deviceFunctions(device())->vkGetDeviceQueue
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

    // Szenen und Simulator gehoeren MainApp. Es baut sie jetzt und reicht die
    // Rohzeiger ueber setScenes() wieder herein. Der Aufruf erfolgt synchron;
    // nach dem emit ist mScene gesetzt (oder bewusst nullptr).
    emit vulkanIsReady(mEngine.get());

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanWindow::releaseEngine()
{
    // Die Szenen gehoeren MainApp und werden dort vor dem Fenster zerstoert.
    // Hier werden nur noch die Zeiger geloest und die Engine freigegeben.
    mScene           = nullptr;
    mDefaultScene    = nullptr;
    mSimulationScene = nullptr;
    mEngine.reset(nullptr);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanWindow::prepareForDeviceRelease()
{
    // Der Renderer darf die Szenen ab jetzt nicht mehr benutzen.
    if (mRenderer != nullptr)
    {
        mRenderer->setScene(nullptr);
    }

    mScene           = nullptr;
    mDefaultScene    = nullptr;
    mSimulationScene = nullptr;

    // MainApp gibt Simulator und Szenen frei, solange Engine und Device noch
    // leben. Der Aufruf erfolgt synchron.
    emit vulkanIsAboutToBeReleased();
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanWindow::setScenes(Scene* defaultScene, Scene* simulationScene)
{
    mDefaultScene    = defaultScene;
    mSimulationScene = simulationScene;
    mScene           = defaultScene;

    if (mScene != nullptr)
    {
        updatePerspective(mScene);

        for (auto& object : mScene->objects)
        {
            object->setObjectMatrix(mTransform.rotMatrix());
        }
    }

    if (mRenderer != nullptr)
    {
        mRenderer->setScene(mScene);
    }

    requestUpdate();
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
    updatePerspective(mDefaultScene);
    updatePerspective(mSimulationScene);
    updatePerspective(mScene);
    QVulkanWindow::resizeEvent(event);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanWindow::updatePerspective(Scene* scene)
{
    if (scene == nullptr)
    {
        return;
    }

    const QSize size   = swapChainImageSize();
    const float aspect = (size.height() > 0) ? float(size.width()) / float(size.height()) : 1.0f;

    mTransform.setPerspective(mFovy, aspect, 0.1f, 100.f);
    scene->perspectivView = mTransform.projectionMatrix() * mTransform.viewMatrix();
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

    if (mScene != nullptr)
    {
        for (auto &o : mScene->objects) 
        {
            o->setObjectMatrix(mTransform.rotMatrix());
        }
    }

    QVulkanWindow::mouseMoveEvent(event);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanWindow::wheelEvent(QWheelEvent* event)
{
    const float delta = -event->angleDelta().y() * M_PI * 0.01 / 120;

    mFovy = std::clamp(mFovy + delta, 0.01f, M_PIf -0.01f);

    updatePerspective(mDefaultScene);
    updatePerspective(mSimulationScene);
    updatePerspective(mScene);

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

void VulkanWindow::draw()
{
    if (mRenderer == nullptr)
    {
        return;
    }

    // Bis die Simulation ihre Instanzdaten veroeffentlicht hat, wird die
    // Default-Szene gezeichnet. Es wird nicht auf den Worker-Thread gewartet.
    Scene* active = mDefaultScene;

    if (mSimulationScene != nullptr && mMainWindow != nullptr)
    {
        auto& simulation = mMainWindow->guiParameter()->simulationParam;

        if (simulation.isInitzialsed.load(std::memory_order_relaxed))
        {
            const uint32_t count = simulation.nAtoms.load(std::memory_order_relaxed);
            mSimulationScene->instanceCount = count;

            // Die Atompositionen liegen in einer Box, deren Kantenlaenge von
            // der Teilchenzahl und der freien Weglange abhaengt. Der Faktor
            // skaliert den Kugelradius in den sichtbaren Bereich.
            const auto  box    = simulation.box.load(std::memory_order_relaxed);
            const float extent = std::max({ box.x, box.y, box.z });

            mSimulationScene->instanceScale = (extent > 0.0f) ? (1.0f / extent) : 1.0f;

            if (count > 0)
            {
                active = mSimulationScene;
            }
        }
    }

    mScene = active;

    if (mScene != nullptr)
    {
        updatePerspective(mScene);

        for (auto& object : mScene->objects)
        {
            object->setObjectMatrix(mTransform.rotMatrix());
        }
    }

    mRenderer->setScene(mScene);
    requestUpdate();
}
//----------------------------------------------------------------------------------------------------------------------

