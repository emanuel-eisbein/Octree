#include "Simulator.h"
#include "Simulation/Atom2OctantPass.h"
#include "Simulation/Inizialiser.h"
#include "Gpu/BufferFactory.h"
#include "Gpu/ComputeContext.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/VulkanEngine.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <exception>
#include <thread>

using namespace Simulation;
using namespace Gpu;

Simulator::Simulator(Parameter* param, VulkanEngine* engine, const Gpu::Buffer& outputBuffer)
    : mParameter(param)
    , mEngine(engine)
    , mCompute((engine != nullptr) ? engine->computeContext() : nullptr)
    , mOutput(outputBuffer)
{
    // Die Publish-Pipeline wird hier auf dem aufrufenden (GUI-)Thread angelegt,
    // nicht im Worker. Der Descriptor-Set wird erst in puplishOutPut() mit den
    // tatsaechlichen Buffern beschrieben, weil mAtoms erst nach der
    // Initialisierung existiert.
    if (!createPublishPipeline())
    {
        fprintf(stderr, "Simulator: publish pipeline is not available\n");
    }

    // Erster Pass der GPU-Simulation. Die Pipeline wird wie die Publish-
    // Pipeline hier auf dem GUI-Thread gebaut; der Atom-Buffer existiert erst
    // nach der Initialisierung im Worker.
    mAtom2Octant = std::make_unique<Atom2OctantPass>(mEngine);

    if (!mAtom2Octant->isValid())
    {
        fprintf(stderr, "Simulator: atoms2Octant pipeline is not available\n");
    }
}
//----------------------------------------------------------------------------------------------------------------------

Simulator::~Simulator()
{
    // Erst den Worker anhalten; danach greift niemand mehr auf die Handles zu.
    stop();

    // mAtoms und mBranches gehoeren dem Simulator. mOutput gehoert der Scene
    // und wird dort freigegeben. Die Engine muss beim Abbau noch leben.
    if (mEngine != nullptr && mEngine->bufferFactory() != nullptr)
    {
        mEngine->bufferFactory()->destroyBuffer(&mAtoms);
        mEngine->bufferFactory()->destroyBuffer(&mBranches);
    }

    // Die Pipeline muss vor der Engine zerstoert werden. Der unique_ptr macht
    // das automatisch; die Factory lebt zu diesem Zeitpunkt noch, weil
    // VulkanWindow die Simulation vor der Engine freigibt.
}
//----------------------------------------------------------------------------------------------------------------------

bool Simulator::createPublishPipeline()
{
    // Set 0, Binding 0 = Atome (Storage, nur lesen)
    // Set 0, Binding 1 = Output/Instanzen (Storage, nur schreiben)
    VkDescriptorSetLayoutBinding bindings[2] = {};

    bindings[0].binding         = 0;
    bindings[0].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags      = VK_SHADER_STAGE_COMPUTE_BIT;

    bindings[1].binding         = 1;
    bindings[1].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags      = VK_SHADER_STAGE_COMPUTE_BIT;

    mPublishPipeline = mEngine->pipelineFactory()->createComputePipeline
    (
        mEngine->renderShaderDir() + "publish.comp.spv",
        bindings,
        2,
        sizeof(Math::vec3) + sizeof(uint32_t)
    );

    return mPublishPipeline != nullptr;
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::start()
{
    // Nicht zweimal starten: mThread.joinable() bleibt true, bis stop()
    // gejoint hat. Ohne diese Pruefung wuerde die Zuweisung an einen bereits
    // laufenden std::thread std::terminate ausloesen.
    if (mParameter == nullptr || mThread.joinable())
    {
        return;
    }

    // hier warten bis wert geschrieben wurde
    mParameter->isRunning.store(true, std::memory_order_release);
    mThread  = std::thread(&Simulator::run, this);
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::stop()
{
    if (mParameter != nullptr)
    {
        // hier wareten bis wert geschrieben wurde
        mParameter->isRunning.store(false, std::memory_order_release);
    }

    if (mThread.joinable())
    {
        mThread.join();
    }
}
//----------------------------------------------------------------------------------------------------------------------

uint32_t Simulator::outputCount() const
{
    return mAtomCount;
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::run()
{
    // hier wirklich warten bis der wert gelesen wurde
    bool isRunning = mParameter->isRunning.load(std::memory_order_acquire);
    bool isInitzialsed = mParameter->isInitzialsed.load(std::memory_order_relaxed);

    if (!isInitzialsed)
    {
        Initializer initer(mParameter, mEngine);

        // Buffer-Erzeugung kann fehlschlagen (kein Speichertyp, Vulkan-Fehler).
        // Eine Exception darf den Thread nicht verlassen, sonst beendet
        // std::terminate das ganze Programm.
        try
        {
            initer.genNormalDistribution();
            mAtoms     = initer.createAtomsBuffer();
            mAtomCount = initer.atomCount();
        }
        catch (const std::exception& error)
        {
            fprintf(stderr, "Simulator: initialization failed: %s\n", error.what());
            mParameter->isRunning.store(false, std::memory_order_release);
            return;
        }

        // Erster GPU-Pass: Oktant jedes Atoms bezueglich der Boxmitte. Die
        // Atome liegen symmetrisch um den Ursprung (genNormalDistribution),
        // der Mittelpunkt der Box ist deshalb (0,0,0). Das Ergebnis steht in
        // Atom::parent; der folgende Oktree-Sort laesst das Feld unveraendert.
        if (mAtom2Octant == nullptr || !mAtom2Octant->run(mAtoms, mAtomCount, 0, Math::vec3{0.f}))
        {
            fprintf(stderr, "Simulator: atoms2Octant pass failed\n");
            mParameter->isRunning.store(false, std::memory_order_release);
            return;
        }

        // Sortieren und Oktree-Bau komplett auf der GPU. Der Atom-Buffer
        // wird dabei in-place umsortiert; es gibt keinen Readback.
        mBranches = initer.sortAtomsOnGpu(mAtoms);

        if (mBranches.buffer == VK_NULL_HANDLE)
        {
            fprintf(stderr, "Simulator: GPU octree sort failed\n");
            mParameter->isRunning.store(false, std::memory_order_release);
            return;
        }

        // Atome -> Output auf der GPU kopieren. Weil vorher sortiert wurde,
        // stimmt die Reihenfolge im Instanz-Buffer mit den Branch-Ranges
        // im Oktree ueberein.
        if (!puplishOutPut())
        {
            mParameter->isRunning.store(false, std::memory_order_release);
            return;
        }

        mParameter->isInitzialsed.store(true, std::memory_order_release);
    }

    while (isRunning)
    {
        printf("I'm working!\n");

        // to simulate havy work
        std::this_thread::sleep_for(std::chrono::seconds(1));

        // hier nicht blockierend lesen, wenn gerade geschrieben wird weiter machen und beim nächsten mal lesen
        isRunning = mParameter->isRunning.load(std::memory_order_relaxed);
    }
}
//----------------------------------------------------------------------------------------------------------------------

bool Simulator::puplishOutPut()
{
    const Math::vec3 box = mParameter->box.load(std::memory_order_relaxed);

    if (mCompute == nullptr || !mCompute->isValid())
    {
        fprintf(stderr, "Simulator: no compute context for publishing\n");
        return false;
    }

    if (mPublishPipeline == nullptr)
    {
        fprintf(stderr, "Simulator: no publish pipeline\n");
        return false;
    }

    if (mAtoms.buffer == VK_NULL_HANDLE || mOutput.buffer == VK_NULL_HANDLE || mAtomCount == 0)
    {
        fprintf(stderr, "Simulator: atom or output buffer is missing\n");
        return false;
    }

    // Set 0, Binding 0 = Atome, Binding 1 = Output. Die Descriptor-Sets werden
    // hier geschrieben, nicht pro Frame; der Context kennt nur das Device.
    if (!mCompute->setStorageBuffer(*mPublishPipeline, 0, mAtoms.buffer) ||
        !mCompute->setStorageBuffer(*mPublishPipeline, 1, mOutput.buffer))
    {
        fprintf(stderr, "Simulator: could not bind the publish buffers\n");
        return false;
    }

    const uint32_t groupCount = (mAtomCount + kLocalSize - 1) / kLocalSize;

    if (!mCompute->begin())
    {
        return false;
    }

    mCompute->bind(*mPublishPipeline);

    // Box zuerst (Offset 0), count direkt dahinter (Offset 12). push() zaehlt
    // den Offset selbst weiter; die Reihenfolge entspricht dem Shader.
    mCompute->push(&box, sizeof(box));
    mCompute->push(&mAtomCount, sizeof(mAtomCount));
    mCompute->dispatch(groupCount);

    // Keine Barrier hier: Die reine Compute-Familie unterstuetzt die
    // VERTEX_INPUT-Stage nicht. Der Host wartet im Context per Fence; die
    // Sichtbarmachung fuer den Vertex-Input passiert im Renderer auf der
    // Graphics-Queue (siehe VulkanRenderer::startNextFrame).
    if (!mCompute->submitAndWait())
    {
        fprintf(stderr, "Simulator: publishing failed\n");
        return false;
    }

    printf("Simulator: published %u atom instances to the GPU\n", mAtomCount);
    return true;
}
//----------------------------------------------------------------------------------------------------------------------
