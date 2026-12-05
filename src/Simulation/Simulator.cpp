#include "Simulator.h"
#include "Simulation/Structures.h"
#include "Simulation/TreeBuilder.h"
#include "Simulation/Averager.h"
#include "Simulation/EnerGrad.h"
#include "Gpu/BufferFactory.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/ComputeContext.h" // IWYU pragma: keep
#include "Graphics/Vertices.h"

#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <glm/geometric.hpp>
#include <memory>
#include <thread>
#include <utility>
#include <vulkan/vulkan_core.h>

using namespace Simulation;
using namespace Gpu;

VkDescriptorSetLayoutBinding makeStorageBinding(uint32_t binding)
{
    VkDescriptorSetLayoutBinding result = {};

    result.binding         = binding;
    result.descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    result.descriptorCount = 1;
    result.stageFlags      = VK_SHADER_STAGE_COMPUTE_BIT;

    return result;
}
//----------------------------------------------------------------------------------------------------------------------

struct AtomPassPush
{
    uint32_t atomCount;
    float    dt;
};
static_assert(sizeof(AtomPassPush) == 8, "AtomPassPush must match the integral shaders");
//----------------------------------------------------------------------------------------------------------------------

struct ReduceErrorPush
{
    uint32_t atomCount;
};
static_assert(sizeof(ReduceErrorPush) == 4, "ReduceErrorPush must match reduceMaxError.comp");
//----------------------------------------------------------------------------------------------------------------------

struct WrapPush
{
    uint32_t atomCount;
    float    boxX;
    float    boxY;
    float    boxZ;
};
static_assert(sizeof(WrapPush) == 16, "WrapPush must match wrapPositions.comp");
//----------------------------------------------------------------------------------------------------------------------

namespace
{
    // Zielbereich fuer die Zahl der Korrektor-Durchlaeufe. Der Regler
    // versucht, im Mittel 2 bis 4 Durchlaeufe zu brauchen: weniger bedeutet
    // verschenkte Genauigkeit/Zeit, mehr bedeutet zu grosses dt.
    constexpr int   kMaxCorrectorIterations = 100;
    constexpr float kIterationTargetLow     = 2.f;
    constexpr float kIterationTargetHigh    = 5.f;

    // Einzelne Ausreisser bis 20 Durchlaeufe werden toleriert. Darueber
    // wird dt sofort deutlich reduziert. Zwischen Zielbereich und 20 wird
    // gestuft zurueckgenommen, damit ein einzelner Ausreisser nicht sofort
    // den ganzen Schritt halbiert.
    constexpr float kIterationHighOutlier   = 10.f;
    constexpr float kIterationOutlier       = 20.f;

    // Glaettung der Iterationszahl (exponentielles Mittel).
    constexpr float kIterationAverageAlpha  = 0.2f;

    // Begrenzung der Aenderung pro Schritt, damit der Regler nicht schwingt.
    constexpr float kDtIncreaseFactor       = 1.05f;
    constexpr float kDtDecreaseFactor       = 0.90f;
    constexpr float kDtHighOutlierFactor    = 0.75f;
    constexpr float kDtOutlierFactor        = 0.50f;

    // Sicherheitsfaktor der Beschleunigungsgrenze:
    //   dt <= safety * sqrt(tolerance / aMax)
    constexpr float kDtAccelerationSafety   = 0.5f;
}
//----------------------------------------------------------------------------------------------------------------------

Simulator::Simulator(Parameter* param, VulkanEngine* engine)
    : mParameter(param)
    , mEngine(engine)
    , mCompute((engine != nullptr) ? engine->computeContext() : nullptr)
    , mRandom(std::random_device{}())
{
    assert(param != nullptr && engine != nullptr && mCompute != nullptr);

    mTreeBuilder = std::make_unique<TreeBuilder>(engine);
    mAverager    = std::make_unique<Averager>(engine);
    mEnerGrad    = std::make_unique<EnerGrad>(engine);

    createPipelines();
}
//----------------------------------------------------------------------------------------------------------------------

Simulator::~Simulator()
{
    // Erst den Worker anhalten; danach greift niemand mehr auf die Handles zu.
    stop(); 

    releaseBuffers();

    mUpdateInstancesPipeline.reset(nullptr);
    mFirstIntegralPipeline.reset(nullptr);
    mSecondIntegralPipeline.reset(nullptr);
    mReduceMaxErrorPipeline.reset(nullptr);
    mReduceMaxAccelerationPipeline.reset(nullptr);
    mIntegrateVelocitiesPipeline.reset(nullptr);
    mWrapPositionsPipeline.reset(nullptr);
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::releaseBuffers()
{
    auto* factory = mEngine->bufferFactory();

    factory->destroyBuffer(&mGpuInstances);
    factory->destroyBuffer(&mGpuMaxAcceleration);
    factory->destroyBuffer(&mGpuMaxError);
    factory->destroyBuffer(&mGpuErrors);
    factory->destroyBuffer(&mNextGpuAtoms);
    factory->destroyBuffer(&mSortedGpuAtoms);
    factory->destroyBuffer(&mGpuBranches);
    factory->destroyBuffer(&mGpuAtoms);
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

bool Simulator::buildBuffers()
{
    auto* factory = mEngine->bufferFactory();

    const VkFlags usage =   VK_BUFFER_USAGE_TRANSFER_SRC_BIT | 
                            VK_BUFFER_USAGE_TRANSFER_DST_BIT | 
                            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;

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

    const uint32_t atomCount = uint32_t(mCpuAtoms.size());

    // mGpuAtoms ist der aktuelle Zustand, mNextGpuAtoms nimmt den neuen
    // Zustand (Praediktor/Korrektor) auf, mSortedGpuAtoms die Baumordnung des
    // Schritts. Alle drei bleiben device-lokal; der TreeBuilder arbeitet
    // direkt auf ihnen, es gibt keine Kopie mehr pro Schritt.
    if (!factory->createBuffer
    (
        atomCount * sizeof(Atom), 
        usage, 
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 
        &mGpuAtoms,
        instanceFamilies,
        instanceFamilyCount
    )) return false;

    if (!factory->createBuffer
    (
        atomCount * sizeof(Atom), 
        usage, 
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 
        &mNextGpuAtoms,
        instanceFamilies,
        instanceFamilyCount
    )) 
    {
        releaseBuffers();
        return false;
    }

    // Baumordnung des aktuellen Schritts. Wird vom TreeBuilder beschrieben und
    // von den Integratoren als "alter" Zustand gelesen.
    if (!factory->createBuffer
    (
        atomCount * sizeof(Atom), 
        usage, 
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 
        &mSortedGpuAtoms,
        instanceFamilies,
        instanceFamilyCount
    )) 
    {
        releaseBuffers();
        return false;
    }

    // Ein Fehler pro Atom, den reduceMaxError.comp auf ein Maximum reduziert.
    if (!factory->createBuffer
    (
        atomCount * sizeof(float), 
        usage, 
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 
        &mGpuErrors
    )) 
    {
        releaseBuffers();
        return false;
    }

    // Kleines Ergebnis-Buffer, host-sichtbar und coherent: Der Simulator-Thread
    // liest den maximalen Fehler nach dem Fence direkt aus dem Mapping.
    if (!factory->createBuffer
    (
        sizeof(float), 
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 
        &mGpuMaxError
    )) 
    {
        releaseBuffers();
        return false;
    }

    // Ergebnis der Beschleunigungs-Reduktion, ebenfalls host-sichtbar fuer
    // die Zeitschritt-Steuerung.
    if (!factory->createBuffer
    (
        sizeof(float), 
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 
        &mGpuMaxAcceleration
    )) 
    {
        releaseBuffers();
        return false;
    }

    // Branch-Buffer: Der TreeBuilder schreibt die Records direkt hier hinein.
    // Er muss host-sichtbar sein, weil der Root-Branch pro Build vom Host
    // initialisiert wird. Bevorzugt device-lokal, sonst host-sichtbar.
    const VkDeviceSize branchBytes = VkDeviceSize(atomCount + 1u) * sizeof(GpuBranch);

    if (!factory->createBuffer
    (
        branchBytes,
        usage | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, 
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT |
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &mGpuBranches,
        instanceFamilies,
        instanceFamilyCount
    )) 
    {
        // Ohne host-sichtbaren Device-Local-Speicher (z. B. kleines BAR) auf
        // normalen host-sichtbaren Speicher ausweichen. Mappbar muss er
        // bleiben, damit der Root geschrieben werden kann.
        if (!factory->createBuffer
        (
            branchBytes,
            usage | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, 
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &mGpuBranches,
            instanceFamilies,
            instanceFamilyCount
        ))
        {
            releaseBuffers();
            return false;
        }
    }

    if(!factory->createBuffer
    (
        atomCount * sizeof(Graphics::RenderInstanceVertex), 
        usage | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, 
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 
        &mGpuInstances,
        instanceFamilies,
        instanceFamilyCount
    ))
    {
        releaseBuffers();
        return false;
    }

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

bool Simulator::swapInstances(Buffer& buffer)
{
    if (mGpuInstances.size != buffer.size) return false;
    if (mGpuInstances.buffer == VK_NULL_HANDLE) return false;
    if (buffer.buffer == VK_NULL_HANDLE) return false;

    // Nicht nur das Memory-Handle tauschen: vkBindBufferMemory bindet den
    // Speicher dauerhaft an einen konkreten VkBuffer. Ein Tausch der
    // Memory-Handles wuerde den Renderer weiterhin auf den alten (leeren)
    // VkBuffer zeigen lassen - alle Instanzen landen dann bei (0,0,0).
    // Der komplette Buffer wird getauscht, damit der Renderer den Buffer mit
    // den hochgeladenen Daten sieht und der naechste Upload in den alten
    // Renderer-Buffer schreibt (Double-Buffering).
    std::swap(mGpuInstances, buffer);
    return true;
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::createPipelines()
{
    auto* pipelines = mEngine->pipelineFactory();
    const std::string& shaderDir = mEngine->renderShaderDir();

    VkDescriptorSetLayoutBinding bindings[3];
    for (uint32_t i = 0; i < 3; ++i) bindings[i] = makeStorageBinding(i);

    mUpdateInstancesPipeline = pipelines->createComputePipeline
    (
        shaderDir + "updateInstances.comp.spv",
        bindings,
        2,
        sizeof(float) * 4
    );

    mFirstIntegralPipeline = pipelines->createComputePipeline
    (
        shaderDir + "firstIntegral.comp.spv",
        bindings,
        2,
        sizeof(AtomPassPush)
    );

    mSecondIntegralPipeline = pipelines->createComputePipeline
    (
        shaderDir + "secondIntegral.comp.spv",
        bindings,
        3,
        sizeof(AtomPassPush)
    );

    mReduceMaxErrorPipeline = pipelines->createComputePipeline
    (
        shaderDir + "reduceMaxError.comp.spv",
        bindings,
        2,
        sizeof(ReduceErrorPush)
    );

    mReduceMaxAccelerationPipeline = pipelines->createComputePipeline
    (
        shaderDir + "reduceMaxAcceleration.comp.spv",
        bindings,
        2,
        sizeof(ReduceErrorPush)
    );

    mIntegrateVelocitiesPipeline = pipelines->createComputePipeline
    (
        shaderDir + "integrateVelocities.comp.spv",
        bindings,
        2,
        sizeof(AtomPassPush)
    );

    mWrapPositionsPipeline = pipelines->createComputePipeline
    (
        shaderDir + "wrapPositions.comp.spv",
        bindings,
        1,
        sizeof(WrapPush)
    );

    assert(mUpdateInstancesPipeline     != nullptr);
    assert(mFirstIntegralPipeline       != nullptr);
    assert(mSecondIntegralPipeline      != nullptr);
    assert(mReduceMaxErrorPipeline       != nullptr);
    assert(mReduceMaxAccelerationPipeline != nullptr);
    assert(mIntegrateVelocitiesPipeline  != nullptr);
    assert(mWrapPositionsPipeline        != nullptr);
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::run()
{
    // hier wirklich warten bis der wert gelesen wurde
    bool isRunning = mParameter->isRunning.load(std::memory_order_acquire);
    bool isInitzialsed = mParameter->isInitzialsed.load(std::memory_order_relaxed);

    if (!isInitzialsed)
    {
        if(initialise())
        {
            mParameter->isInitzialsed.store(true, std::memory_order_release);
            updateInstances();
        }
        else isRunning = false;
    }

    while (isRunning)
    {
        auto start = std::chrono::steady_clock::now();
        step();
        auto end = std::chrono::steady_clock::now();
        printf("simulation step: %lfms\n", std::chrono::duration<double, std::milli>(end - start).count());

        updateInstances();
        
        // hier nicht blockierend lesen, wenn gerade geschrieben wird weiter machen und beim nächsten mal lesen
        isRunning = mParameter->isRunning.load(std::memory_order_relaxed);
    }
}
//----------------------------------------------------------------------------------------------------------------------

bool Simulator::initialise()
{
    auto start = std::chrono::steady_clock::now();
    genNormalDistribution();
    auto end = std::chrono::steady_clock::now();
    printf("genNormalDistribution(): %lfms\n", std::chrono::duration<double, std::milli>(end - start).count());

    // genNormalDistribution() legt die Box fest; die lokalen Parameter
    // muessen deshalb erst danach geladen werden.
    mTheta = mParameter->theta.load(std::memory_order_relaxed);
    mBox   = mParameter->box.load(std::memory_order_relaxed);
    mDt    = mParameter->dt.load(std::memory_order_relaxed);

    start = std::chrono::steady_clock::now();
    if (!buildBuffers()) return false;
    end = std::chrono::steady_clock::now();
    printf("buildBuffers():          %lfms\n", std::chrono::duration<double, std::milli>(end - start).count());

    // Erster Build direkt aus den Host-Atomen. Das Ergebnis landet in
    // mGpuAtoms, die Branch-Records in mGpuBranches. Danach arbeiten alle
    // Schritte ohne Kopie direkt auf den Simulator-Buffern.
    start = std::chrono::steady_clock::now();
    if (!mTreeBuilder->buildTree(mCpuAtoms, mGpuAtoms, mGpuBranches, mBox)) return false;
    end = std::chrono::steady_clock::now();
    printf("buildTree():             %lfms\n", std::chrono::duration<double, std::milli>(end - start).count());

    start = std::chrono::steady_clock::now();
    if (!mAverager->calculate
        (
            mGpuAtoms, 
            mGpuBranches, 
            mTreeBuilder->branchCount(), 
            mTreeBuilder->gpuLevels(), 
            mTreeBuilder->levelCount()
        )
    ) return false;
    end = std::chrono::steady_clock::now();
    printf("calculateCom():          %lfms\n", std::chrono::duration<double, std::milli>(end - start).count());

    start = std::chrono::steady_clock::now();
    if (!mEnerGrad->calculate
        (
            mGpuAtoms, 
            mTreeBuilder->atomCount(), 
            mGpuBranches,
            mTreeBuilder->branchCount(),
            mBox, 
            mTheta
        ) 
    ) return false;
    end = std::chrono::steady_clock::now();
    printf("calculateAcceleration(): %lfms\n", std::chrono::duration<double, std::milli>(end - start).count());

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::genNormalDistribution()
{
    using namespace Math;

    const auto  nAtoms = mParameter->nAtoms.load(std::memory_order_relaxed);
    const auto  freelength = mParameter->freelength.load(std::memory_order_relaxed);
    const float boxDim = cbrt(1.f*nAtoms) * freelength;
    const auto  box = vec3(boxDim, boxDim, boxDim);
    const float rStandard = 0.25f;
    const float rMax2     = boxDim * boxDim * rStandard * rStandard;

    mParameter->box.store(box, std::memory_order_relaxed);
    mCpuAtoms.clear();
    mCpuAtoms.resize(nAtoms);

    // Die Verteilungen einmal anlegen statt pro Atom und Versuch.
    //std::normal_distribution<float> distX(0.f, box.x * rStandard);
    //std::normal_distribution<float> distY(0.f, box.y * rStandard);
    //std::normal_distribution<float> distZ(0.f, box.z * rStandard);
    std::normal_distribution<float> distM(1.f, 25.f);

    std::uniform_real_distribution<float> distX(-box.x * rStandard, box.x * rStandard);
    std::uniform_real_distribution<float> distY(-box.y * rStandard, box.y * rStandard);
    std::uniform_real_distribution<float> distZ(-box.z * rStandard, box.z * rStandard);

    // mRandom ist nicht threadsicher, deshalb bleibt die Erzeugung seriell.
    for (int i = 0; i < int(nAtoms); ++i)
    {
        while (true)
        {
            const vec3 p{distX(mRandom), distY(mRandom), distZ(mRandom)*5e-1 };
            const float r2 = dot(p, p);

            if (r2 < rMax2)
            {
                mCpuAtoms[i].pos  = p;
                mCpuAtoms[i].mass = 1.0; //std::max(distM(mRandom), 1.f);
                mCpuAtoms[i].vel = -glm::cross(p, {0.f, 0.f, 1.f}) * 1.8e-2f;

                break;
            }
        }
    }

    printf("Atoms ready!\n");
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::updateInstances()
{
    bool isOutPutReady = mParameter->isOutPutReady.load(std::memory_order_relaxed);
    
    if(isOutPutReady) return;

    const struct Push
    {
        uint32_t atomCount;
        float bx; 
        float by; 
        float bz;
    } push
    {
        mTreeBuilder->atomCount(), 
        mBox.x, 
        mBox.y, 
        mBox.z
    };

    isOutPutReady = mCompute->setStorageBuffer(*mUpdateInstancesPipeline, 0, mGpuAtoms.buffer) &&
                    mCompute->setStorageBuffer(*mUpdateInstancesPipeline, 1, mGpuInstances.buffer);
    
    if(!isOutPutReady) return;

    isOutPutReady = mCompute->begin();
    if(!isOutPutReady) return;

    mCompute->bind(*mUpdateInstancesPipeline);
    mCompute->push(&push, sizeof(Push));
    mCompute->dispatch((push.atomCount + WorkGroubSize - 1u) / WorkGroubSize);

    isOutPutReady = mCompute->submitAndWait();

    mParameter->isOutPutReady.store(isOutPutReady, std::memory_order_release);
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::wrapPositions()
{
    const uint32_t atomCount = mTreeBuilder->atomCount();

    if (atomCount == 0u) return;

    // Eine Box mit Kantenlaenge 0 wuerde in floor(p / 0) dividieren.
    if (mBox.x <= 0.f || mBox.y <= 0.f || mBox.z <= 0.f) return;

    const WrapPush push{atomCount, mBox.x, mBox.y, mBox.z};

    // In-place auf dem aktuellen Zustand: Der Baum wird direkt danach aus den
    // gefalteten Positionen neu aufgebaut.
    if (!mCompute->setStorageBuffer(*mWrapPositionsPipeline, 0, mGpuAtoms.buffer))
    {
        fprintf(stderr, "wrapPositions: could not bind the buffer\n");
        return;
    }

    if (!mCompute->begin()) return;

    mCompute->bind(*mWrapPositionsPipeline);
    mCompute->push(&push, sizeof(push));
    mCompute->dispatch((atomCount + WorkGroubSize - 1u) / WorkGroubSize);

    if (!mCompute->submitAndWait())
    {
        fprintf(stderr, "wrapPositions: dispatch failed\n");
    }
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::firstIntegral()
{
    const uint32_t atomCount = mTreeBuilder->atomCount();

    if (atomCount == 0u) return;

    const AtomPassPush push{atomCount, mDt};

    // old = Baum-Zustand in mSortedGpuAtoms, next = Praediktor in mNextGpuAtoms.
    if (!mCompute->setStorageBuffer(*mFirstIntegralPipeline, 0, mSortedGpuAtoms.buffer) ||
        !mCompute->setStorageBuffer(*mFirstIntegralPipeline, 1, mNextGpuAtoms.buffer))
    {
        fprintf(stderr, "firstIntegral: could not bind the buffers\n");
        return;
    }

    if (!mCompute->begin()) return;

    mCompute->bind(*mFirstIntegralPipeline);
    mCompute->push(&push, sizeof(push));
    mCompute->dispatch((atomCount + WorkGroubSize - 1u) / WorkGroubSize);

    if (!mCompute->submitAndWait())
    {
        fprintf(stderr, "firstIntegral: dispatch failed\n");
    }
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::secondIntegral()
{
    const uint32_t atomCount = mTreeBuilder->atomCount();

    if (atomCount == 0u) return;

    const AtomPassPush push{atomCount, mDt};

    // old = Baum-Zustand (mSortedGpuAtoms), next = aktueller
    // Praediktor/Korrektor (mNextGpuAtoms), errors = Fehler pro Atom fuer
    // reduceMaxError().
    if (!mCompute->setStorageBuffer(*mSecondIntegralPipeline, 0, mSortedGpuAtoms.buffer) ||
        !mCompute->setStorageBuffer(*mSecondIntegralPipeline, 1, mNextGpuAtoms.buffer)    ||
        !mCompute->setStorageBuffer(*mSecondIntegralPipeline, 2, mGpuErrors.buffer))
    {
        fprintf(stderr, "secondIntegral: could not bind the buffers\n");
        return;
    }

    if (!mCompute->begin()) return;

    mCompute->bind(*mSecondIntegralPipeline);
    mCompute->push(&push, sizeof(push));
    mCompute->dispatch((atomCount + WorkGroubSize - 1u) / WorkGroubSize);

    if (!mCompute->submitAndWait())
    {
        fprintf(stderr, "secondIntegral: dispatch failed\n");
    }
}
//----------------------------------------------------------------------------------------------------------------------

float Simulator::reduceMaxError()
{
    const uint32_t atomCount = mTreeBuilder->atomCount();

    if (atomCount == 0u) return 0.f;

    const ReduceErrorPush push{atomCount};

    if (!mCompute->setStorageBuffer(*mReduceMaxErrorPipeline, 0, mGpuErrors.buffer) ||
        !mCompute->setStorageBuffer(*mReduceMaxErrorPipeline, 1, mGpuMaxError.buffer))
    {
        fprintf(stderr, "reduceMaxError: could not bind the buffers\n");
        return 0.f;
    }

    if (!mCompute->begin()) return 0.f;

    mCompute->bind(*mReduceMaxErrorPipeline);
    mCompute->push(&push, sizeof(push));
    mCompute->dispatch(1);

    if (!mCompute->submitAndWait())
    {
        fprintf(stderr, "reduceMaxError: dispatch failed\n");
        return 0.f;
    }

    if (mGpuMaxError.mappedMemory == nullptr) return 0.f;

    // HOST_COHERENT: nach dem Fence ist der Shader-Wert direkt lesbar.
    return *static_cast<const float*>(mGpuMaxError.mappedMemory);
}
//----------------------------------------------------------------------------------------------------------------------

float Simulator::reduceMaxAcceleration()
{
    const uint32_t atomCount = mTreeBuilder->atomCount();

    if (atomCount == 0u) return 0.f;

    const ReduceErrorPush push{atomCount};

    // mNextGpuAtoms enthaelt nach dem letzten EnerGrad-Pass die aktuelle
    // Beschleunigung jedes Atoms.
    if (!mCompute->setStorageBuffer(*mReduceMaxAccelerationPipeline, 0, mNextGpuAtoms.buffer) ||
        !mCompute->setStorageBuffer(*mReduceMaxAccelerationPipeline, 1, mGpuMaxAcceleration.buffer))
    {
        fprintf(stderr, "reduceMaxAcceleration: could not bind the buffers\n");
        return 0.f;
    }

    if (!mCompute->begin()) return 0.f;

    mCompute->bind(*mReduceMaxAccelerationPipeline);
    mCompute->push(&push, sizeof(push));
    mCompute->dispatch(1);

    if (!mCompute->submitAndWait())
    {
        fprintf(stderr, "reduceMaxAcceleration: dispatch failed\n");
        return 0.f;
    }

    if (mGpuMaxAcceleration.mappedMemory == nullptr) return 0.f;

    return *static_cast<const float*>(mGpuMaxAcceleration.mappedMemory);
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::updateTimestep(int correctorPasses, float maxAcceleration)
{
    const float passes = float(correctorPasses);

    mAverageIterations += kIterationAverageAlpha * (passes - mAverageIterations);

    float factor = 1.f;

    if (passes > kIterationOutlier)
    {
        // Ausreisser: sofort deutlich kleiner, damit der naechste Schritt
        // wieder in den Zielbereich kommt.
        factor = kDtOutlierFactor;
    }
    else if (passes > kIterationHighOutlier)
    {
        factor = kDtHighOutlierFactor;
    }
    else if (passes > kIterationTargetHigh)
    {
        factor = kDtDecreaseFactor;
    }
    else if (mAverageIterations > kIterationTargetHigh)
    {
        factor = kDtDecreaseFactor;
    }
    else if (mAverageIterations < kIterationTargetLow)
    {
        factor = kDtIncreaseFactor;
    }

    float nextDt = mAdaptiveDt * factor;

    // Beschleunigungsgrenze: begrenzt die durch Beschleunigung verursachte
    // Verschiebung pro Schritt. Sehr enge Kontakte reduzieren dt damit
    // unabhaengig von der Iterationszahl.
    if (maxAcceleration > 0.f)
    {
        const float tolerance = mParameter->dtAccelerationTolerance.load(std::memory_order_relaxed);
        const float dtAcc     = kDtAccelerationSafety * std::sqrt(tolerance / maxAcceleration);
        nextDt = std::min(nextDt, dtAcc);
    }

    const float dtMin = mParameter->dtMin.load(std::memory_order_relaxed);
    const float dtMax = mParameter->dtMax.load(std::memory_order_relaxed);

    nextDt = std::clamp(nextDt, dtMin, dtMax);

    mAdaptiveDt = nextDt;
    mParameter->currentDt.store(nextDt, std::memory_order_relaxed);
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::integrateVelocities()
{
    const uint32_t atomCount = mTreeBuilder->atomCount();

    if (atomCount == 0u) return;

    const AtomPassPush push{atomCount, mDt};

    // old = Baum-Zustand (mSortedGpuAtoms), next = fertiger neuer Zustand
    // (mNextGpuAtoms).
    if (!mCompute->setStorageBuffer(*mIntegrateVelocitiesPipeline, 0, mSortedGpuAtoms.buffer) ||
        !mCompute->setStorageBuffer(*mIntegrateVelocitiesPipeline, 1, mNextGpuAtoms.buffer))
    {
        fprintf(stderr, "integrateVelocities: could not bind the buffers\n");
        return;
    }

    if (!mCompute->begin()) return;

    mCompute->bind(*mIntegrateVelocitiesPipeline);
    mCompute->push(&push, sizeof(push));
    mCompute->dispatch((atomCount + WorkGroubSize - 1u) / WorkGroubSize);

    if (!mCompute->submitAndWait())
    {
        fprintf(stderr, "integrateVelocities: dispatch failed\n");
    }
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::step()
{
    // Parameter koennen sich zur Laufzeit aendern.
    mTheta = mParameter->theta.load(std::memory_order_relaxed);
    mBox   = mParameter->box.load(std::memory_order_relaxed);

    const float requestedDt = mParameter->dt.load(std::memory_order_relaxed);
    const bool  adaptiveDt  = mParameter->adaptiveDt.load(std::memory_order_relaxed);

    // Eine Aenderung an Parameter::dt setzt den Regler auf den neuen
    // Startwert zurueck; sonst wuerde die Anpassung die Nutzereingabe
    // ignorieren.
    const float dtTolerance = 1e-9f * std::max(1.f, std::fabs(requestedDt));

    if (!mAdaptiveDtInitialised || std::fabs(requestedDt - mRequestedDt) > dtTolerance)
    {
        mAdaptiveDt            = requestedDt;
        mRequestedDt           = requestedDt;
        mAverageIterations     = kIterationTargetLow;
        mAdaptiveDtInitialised = true;
    }

    mDt = adaptiveDt ? mAdaptiveDt : requestedDt;
    mParameter->currentDt.store(mDt, std::memory_order_relaxed);

    const uint32_t atomCount = mTreeBuilder->atomCount();

    // Wie in der CPU-Referenz zuerst in die periodische Box zurueckfalten,
    // damit Baum und Minimum-Image-Distanzen gueltig bleiben.
    wrapPositions();

    // Der Baum wird direkt aus dem aktuellen Zustand (mGpuAtoms) gebaut. Die
    // Baumordnung landet in mSortedGpuAtoms, die Branch-Records in mGpuBranches.
    // Es wird kein Atom-/Branch-Buffer mehr kopiert.
    if (!mTreeBuilder->buildTree(mGpuAtoms, mSortedGpuAtoms, mGpuBranches, atomCount, mBox))
    {
        fprintf(stderr, "Simulator::step: buildTree failed\n");
        return;
    }

    // mSortedGpuAtoms (Baumordnung) -> mNextGpuAtoms (Praediktor).
    firstIntegral();

    // center of mass des Praediktors
    if (!mAverager->calculate
        (
            mNextGpuAtoms, 
            mGpuBranches, 
            mTreeBuilder->branchCount(), 
            mTreeBuilder->gpuLevels(), 
            mTreeBuilder->levelCount()
        )
    )
    {
        fprintf(stderr, "Simulator::step: calculateCom (predictor) failed\n");
        return;
    }

    float oldError = 1e5f;

    // Zaehlt die tatsaechlich ausgefuehrten Korrektor-Durchlaeufe. Der
    // Regler bezieht sich auf diese Zahl (Ziel: im Mittel 2 bis 4).
    int correctorPasses = 0;
    while (correctorPasses < kMaxCorrectorIterations)
    {
        ++correctorPasses;

        if (!mEnerGrad->calculate
            (
                mNextGpuAtoms, 
                atomCount, 
                mGpuBranches,
                mTreeBuilder->branchCount(),
                mBox, 
                mTheta
            )
        )
        {
            fprintf(stderr, "Simulator::step: calculateAcceleration failed\n");
            return;
        }

        secondIntegral();

        if (!mAverager->calculate
            (
                mNextGpuAtoms, 
                mGpuBranches, 
                mTreeBuilder->branchCount(), 
                mTreeBuilder->gpuLevels(), 
                mTreeBuilder->levelCount()
            )
        )
        {
            fprintf(stderr, "Simulator::step: calculateCom (corrector) failed\n");
            return;
        }

        const float error = reduceMaxError();

        if (error < 1e-5f || std::fabs(error - oldError) < 1e-5f) break;

        oldError = error;
    }

    printf("Iterations: %2d dt: %14.7e ", correctorPasses, mDt);

    if (adaptiveDt)
    {
        const float maxAcceleration = reduceMaxAcceleration();
        updateTimestep(correctorPasses, maxAcceleration);
    }

    integrateVelocities();

    // mGpuAtoms (alter Zustand) und mNextGpuAtoms (neuer Zustand) tauschen,
    // damit im naechsten Schritt wieder mGpuAtoms der aktuelle Zustand ist.
    std::swap(mGpuAtoms, mNextGpuAtoms);
}
//----------------------------------------------------------------------------------------------------------------------