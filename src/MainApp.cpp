#include "MainApp.h"

#include "Gui/GpuView.h"
#include "Gui/MainWindow.h"
#include "Gui/VulkanWindow.h"
#include "Graphics/Geometry/GeometryDiscriptor.h"
#include "Graphics/RenderObject.h"
#include "Graphics/Scene.h"
#include "Gpu/BufferFactory.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/VulkanEngine.h"
#include "Simulation/Simulator.h"
#include "Simulation/Structures.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <stdexcept>


namespace {

using Scene      = Graphics::Scene;
using Descriptor = Graphics::Geometry::GeometryDiscriptor;

// Push-Constants: pv (0), model (64), Licht (128..207), scale (208).
// Der Vertex-Range reicht bis 212, weil scale hinter dem Fragment-Block
// liegt; der Fragment-Block bleibt dadurch 16-Byte-aligned.
constexpr uint32_t kMatrixBytes = sizeof(Math::mat4) * 2;   // 128
constexpr uint32_t kLightBytes  = sizeof(Scene::Light);     // 80

// Baut die Render-Pipeline fuer eine Szene. Beide Szenen benutzen dasselbe
// Push-Constant-Layout; nur das Vertex-Format und der Instanz-Schalter
// unterscheiden sich.
bool createScenePipeline
(
    Gpu::VulkanEngine* engine,
    Scene&             scene,
    const Descriptor&  descriptor
)
{
    if (engine == nullptr || engine->pipelineFactory() == nullptr)
    {
        return false;
    }

    unsigned push[2];
    push[0] = kMatrixBytes + kLightBytes + sizeof(float);    // 212
    push[1] = kLightBytes;                                   // 80

    scene.pipeline = engine->pipelineFactory()->createRenderPipeline
    (
        engine->renderShaderDir(),
        engine->renderPass(),
        engine->sampleCountFlagBits(),
        descriptor.vertexType,
        push,
        descriptor.instanced,
        kMatrixBytes
    );

    return scene.pipeline != nullptr;
}

} // namespace ---------------------------------------------------------------------------------------------------------

MainApp::MainApp(QObject* parent) : QObject(parent)
{
    // Muss zur Shader-Kompilierung passen (glslc --target-env=vulkan1.2).
    mInstance.setApiVersion(QVersionNumber(1, 2));

    // Validation-Layer nur aktivieren, wenn er installiert ist; sonst meldet
    // Qt beim Erzeugen der Instance nur eine Warnung.
    if (mInstance.supportedLayers().contains(QByteArrayLiteral("VK_LAYER_KHRONOS_validation")))
    {
        mInstance.setLayers({ QByteArrayLiteral("VK_LAYER_KHRONOS_validation") });
    }
        
    if (!mInstance.create())
    {
        qFatal("Could not create the Vulkan instance (error %d)", int(mInstance.errorCode()));
        exit(-1);
    }
    
    mWindow = std::make_unique<Gui::MainWindow>(&mInstance);

    mVulkanWindow = (mWindow->gpuView() != nullptr) ? mWindow->gpuView()->vulkanWindow() : nullptr;

    // Signal-Kette: VulkanWindow -> GpuView -> MainWindow -> MainApp.
    // Sobald Device und Engine bereit sind, baut MainApp die Szenen.
    connect
    (
        mWindow.get(),
        &Gui::MainWindow::vulkanIsReady,
        this,
        &MainApp::onVulkanIsReady
    );

    // Vor dem Device-Abbau muss MainApp Simulator und Szenen freigeben. Das
    // VulkanWindow meldet das aus dem Renderer heraus, solange die Engine noch
    // lebt.
    if (mVulkanWindow != nullptr)
    {
        connect
        (
            mVulkanWindow,
            &Gui::VulkanWindow::vulkanIsAboutToBeReleased,
            this,
            &MainApp::onVulkanAboutToRelease
        );
    }

    connect
    (
        mWindow.get(),
        &Gui::MainWindow::simulationToggled,
        this,
        &MainApp::onSimulationToggled
    );

    // Die Simulation initialisiert im Worker. Sobald die Instanzdaten
    // veroeffentlicht sind, meldet MainApp die Simulationsszene an das
    // Fenster. Der Timer laeuft nur, solange diese Umschaltung aussteht.
    mSceneTimer.setInterval(100);
    connect(&mSceneTimer, &QTimer::timeout, this, &MainApp::updateActiveScene);

    connect(mWindow.get(), &Gui::MainWindow::shereScaleChanged, this, [this]()
    {
        if(mSceneTimer.isActive())
        {
            mSceneTimer.stop();
        }
        mSceneTimer.start();
    });
}
//----------------------------------------------------------------------------------------------------------------------

MainApp::~MainApp()
{
    // Beim Zerstoeren des Fensters kann releaseResources() erneut laufen. Die
    // Verbindung wird geloest, damit der Slot nicht auf einem bereits
    // teilweise zerstoerten MainApp ausgefuehrt wird.
    if (mVulkanWindow != nullptr)
    {
        disconnect(mVulkanWindow, nullptr, this, nullptr);
    }

    // Falls das Device noch lebt (Fenster wurde nie geschlossen), Szenen und
    // Simulator jetzt freigeben, solange Engine und Device noch existieren.
    onVulkanAboutToRelease();
}
//----------------------------------------------------------------------------------------------------------------------

void MainApp::show()
{
    mWindow->show();
}
//----------------------------------------------------------------------------------------------------------------------

void MainApp::onVulkanIsReady(MainApp::GpuEngine* engine)
{
    mEngine = engine;

    if (mVulkanWindow == nullptr)
    {
        fprintf(stderr, "MainApp: no VulkanWindow to receive the scenes\n");
        return;
    }

    ScenePtr defaultScene;
    ScenePtr simulationScene;

    try
    {
        defaultScene = buildDefaultScene();
    }
    catch (const std::exception& error)
    {
        fprintf(stderr, "MainApp: could not build the default scene: %s\n", error.what());
    }

    try
    {
        simulationScene = buildSimulationScene();
    }
    catch (const std::exception& error)
    {
        fprintf(stderr, "MainApp: could not build the simulation scene: %s\n", error.what());
    }

    // Die Rohzeiger bleiben gueltig, wenn die unique_ptr in den Vektor
    // wandern: verschoben wird der Zeiger, nicht das Scene-Objekt.
    if (defaultScene != nullptr)
    {
        mDefaultScene = defaultScene.get();
        mScenes.push_back(std::move(defaultScene));
    }

    if (simulationScene != nullptr)
    {
        mSimulationScene = simulationScene.get();
        mScenes.push_back(std::move(simulationScene));
    }

    // Zunaechst die Default-Szene zeichnen. Sobald die Simulation ihre
    // Instanzdaten veroeffentlicht hat, meldet updateActiveScene() die
    // Simulationsszene.
    mVulkanWindow->setScene((mDefaultScene != nullptr) ? mDefaultScene : mSimulationScene);
}
//----------------------------------------------------------------------------------------------------------------------

void MainApp::onVulkanAboutToRelease()
{
    // Reihenfolge: erst der Simulator (Atom-/Branch-Buffer und Publish-
    // Pipeline), dann die Szenen (Meshes, Texturen, Render-Pipelines und
    // Instanz-Buffer). Alles muss verschwinden, solange Engine und Device
    // noch leben.
    mSceneTimer.stop();

    if (mSimulation != nullptr)
    {
        mSimulation->stop();
        mSimulation.reset();
    }

    mScenes.clear();
    mDefaultScene    = nullptr;
    mSimulationScene = nullptr;
    mEngine          = nullptr;
}
//----------------------------------------------------------------------------------------------------------------------

void MainApp::onSimulationToggled(bool running)
{
    if (mSimulation == nullptr)
    {
        return;
    }

    if (running)
    {
        mSimulation->start();

        // Die Instanzdaten entstehen im Worker; der Timer schaltet um, sobald
        // sie bereitstehen.
        mSceneTimer.start();
    }
    else
    {
        mSimulation->stop();

        // Falls die Initialisierung erst waehrend stop() fertig wurde, jetzt
        // noch umschalten. Danach ist kein Polling mehr noetig.
        updateActiveScene();
        mSceneTimer.stop();
    }
}
//----------------------------------------------------------------------------------------------------------------------

void MainApp::updateActiveScene()
{
    if (mSimulationScene == nullptr || mWindow == nullptr || mVulkanWindow == nullptr)
    {
        mSceneTimer.stop();
        return;
    }

    auto& simulation = mWindow->guiParameter()->simulationParam;

    if (!simulation.isInitzialsed.load(std::memory_order_acquire))
    {
        return;
    }

    if(mSimulation->swapInstances(mSimulationScene->instances))
    {
        simulation.isOutPutReady.store(false, std::memory_order_release);
    }
    else return;

    const auto  box    = simulation.box.load(std::memory_order_relaxed);
    const float extent = std::max({ box.x, box.y, box.z });
    const float scale  = mWindow->guiParameter()->spherScale;

    mSimulationScene->instanceScale = (extent > 0.0f) ? (scale / extent) : 1.0f;

    mVulkanWindow->setScene(mSimulationScene, [this](){updatedSimulationData();});
    mSceneTimer.stop();
}
//----------------------------------------------------------------------------------------------------------------------

MainApp::ScenePtr MainApp::buildDefaultScene()
{
    if (mEngine == nullptr)
    {
        throw std::runtime_error("MainApp: no Vulkan engine for the default scene");
    }

    auto scene = std::make_unique<Graphics::Scene>();

    scene->light        = (mWindow != nullptr) ? &mWindow->guiParameter()->lightParam : nullptr;
    scene->bufferFactory= mEngine->bufferFactory();
    scene->instanced    = false;

    // Eine einzelne Kugel im Ursprung, ohne Instanz-Buffer.
    Descriptor descriptor = {};
    descriptor.meshType    = Descriptor::MeshTyp::SphereMesh;
    descriptor.vertexType  = Graphics::VertexFormat::RenderPNVertex;
    descriptor.param       = 8;
    descriptor.instanced   = false;

    scene->objects.push_back(mEngine->createRenderObject(descriptor));

    if (scene->objects.back() == nullptr || !scene->objects.back()->isValid())
    {
        throw std::runtime_error("MainApp: could not create the default sphere");
    }

    scene->objects.back()->setObjectMatrix(Math::identity());

    if (!createScenePipeline(mEngine, *scene, descriptor))
    {
        throw std::runtime_error("MainApp: could not create the default scene pipeline");
    }

    return scene;
}
//----------------------------------------------------------------------------------------------------------------------

MainApp::ScenePtr MainApp::buildSimulationScene()
{
    if (mEngine == nullptr || mWindow == nullptr)
    {
        throw std::runtime_error("MainApp: no Vulkan engine or window for the simulation scene");
    }

    // Instanz-Buffer: ein Output-Eintrag pro Atom. Der Compute-Shader
    // (publish.comp) schreibt hinein, der Renderer liest ihn als Vertex-
    // Buffer mit Instanz-Rate. Compute- und Graphics-Queue benutzen denselben
    // Buffer, deshalb CONCURRENT (kein Ownership-Transfer noetig).
    const uint32_t nAtoms = mWindow->guiParameter()->simulationParam.nAtoms.load(std::memory_order_relaxed);

    if (nAtoms == 0)
    {
        throw std::runtime_error("MainApp: the simulation has no atoms");
    }

    auto scene = std::make_unique<Graphics::Scene>();

    scene->light         = &mWindow->guiParameter()->lightParam;
    scene->bufferFactory = mEngine->bufferFactory();
    scene->instanced     = true;
    scene->instanceCount = nAtoms;
    scene->instanceScale = 1.0f;

    // Dieselbe Kugel wie in der Default-Szene, aber als Instanz-Mesh.
    Descriptor descriptor = {};
    descriptor.meshType    = Descriptor::MeshTyp::SphereMesh;
    descriptor.vertexType  = Graphics::VertexFormat::RenderPNVertex;
    descriptor.param       = 8;
    descriptor.instanced   = true;

    scene->objects.push_back(mEngine->createRenderObject(descriptor));

    if (scene->objects.back() == nullptr || !scene->objects.back()->isValid())
    {
        throw std::runtime_error("MainApp: could not create the simulation sphere");
    }

    scene->objects.back()->setObjectMatrix(Math::identity());

    if (!createScenePipeline(mEngine, *scene, descriptor))
    {
        throw std::runtime_error("MainApp: could not create the simulation scene pipeline");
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

    if (!mEngine->bufferFactory()->createBuffer
    (
        instanceSize,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
        &scene->instances,
        nullptr,
        0,
        instanceFamilies,
        instanceFamilyCount
    ))
    {
        throw std::runtime_error("MainApp: could not create the instance buffer");
    }

    // TODO wieder einkommentieren wen GpuSimulator fertig ist
    // Der Simulator schreibt spaeter in scene->instances. Er wird hier
    // angelegt, aber erst durch den Start/Stop-Button gestartet.
    //mSimulation = std::make_unique<Simulation::Simulator>
    //(
    //    &mWindow->guiParameter()->simulationParam,
    //    mEngine,
    //    scene->instances
    //);

    // TODO rausnehmen, wenn GpuSimulator fertig ist
    mSimulation = std::make_unique<Simulation::CpuSimulator>(&mWindow->guiParameter()->simulationParam, mEngine);

    return scene;
}
//----------------------------------------------------------------------------------------------------------------------

void MainApp::updatedSimulationData()
{
    auto& simulation = mWindow->guiParameter()->simulationParam;
    if(simulation.isOutPutReady.load(std::memory_order_acquire))
    {
        if(mSimulationScene != nullptr && mSimulation->swapInstances(mSimulationScene->instances))
        {
            simulation.isOutPutReady.store(false, std::memory_order_release);
            mVulkanWindow->setScene(mSimulationScene, [this](){updatedSimulationData();});
        }
    }
}
//----------------------------------------------------------------------------------------------------------------------

