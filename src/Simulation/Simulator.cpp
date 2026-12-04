#include "Simulator.h"
//#include "Gpu/VulkanEngine.h"
#include "Simulation/Structures.h"
#include "Simulation/TreeBuilder.h"
#include "Simulation/Averager.h"
#include "Simulation/EnerGrad.h"
#include "Gpu/BufferFactory.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/ComputeContext.h"
#include "Graphics/Vertices.h"

#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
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

    auto* factory = mEngine->bufferFactory();

    factory->destroyBuffer(&mGpuInstances);
    factory->destroyBuffer(&mGpuBranches);
    factory->destroyBuffer(&mGpuAtoms);

    mUpdateInstancesPipeline.reset(nullptr);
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

    const VkFlags accessFlags = VK_ACCESS_SHADER_READ_BIT   |
                                VK_ACCESS_SHADER_WRITE_BIT  |
                                VK_ACCESS_TRANSFER_READ_BIT |
                                VK_ACCESS_TRANSFER_WRITE_BIT;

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

    if (!factory->createBuffer
    (
        mTreeBuilder->atomCount() * sizeof(Atom), 
        usage, 
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 
        &mGpuAtoms,
        instanceFamilies,
        instanceFamilyCount
    )) return false;

    if(!factory->copyBuffer
    (
        mTreeBuilder->gpuAtoms().buffer, 
        mGpuAtoms.buffer, 
        mTreeBuilder->atomCount() * sizeof(Atom), 
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 
        VK_ACCESS_SHADER_WRITE_BIT, 
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, 
        accessFlags, 
        mEngine->computeQueue(), 
        mEngine->computeQueueFamilyIndex()
    )) 
    {
        factory->destroyBuffer(&mGpuAtoms);
        return false;
    }

    if (!factory->createBuffer
    (
        mTreeBuilder->branchCount() * sizeof(GpuBranch), 
        usage | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, 
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 
        &mGpuBranches,
        instanceFamilies,
        instanceFamilyCount
    )) 
    {
        factory->destroyBuffer(&mGpuAtoms);
        return false;
    }

    if(!factory->copyBuffer
    (
        mTreeBuilder->gpuBranches().buffer, 
        mGpuBranches.buffer, 
        mTreeBuilder->branchCount() * sizeof(GpuBranch), 
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 
        VK_ACCESS_SHADER_WRITE_BIT, 
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, 
        accessFlags, 
        mEngine->computeQueue(), 
        mEngine->computeQueueFamilyIndex()
    ))
    {
        factory->destroyBuffer(&mGpuAtoms);
        factory->destroyBuffer(&mGpuBranches);
        return false;
    }

    if(!factory->createBuffer
    (
        mTreeBuilder->atomCount() * sizeof(Graphics::RenderInstanceVertex), 
        usage | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, 
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 
        &mGpuInstances,
        instanceFamilies,
        instanceFamilyCount
    ))
    {
        factory->destroyBuffer(&mGpuBranches);
        factory->destroyBuffer(&mGpuAtoms);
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

    VkDescriptorSetLayoutBinding bindings[2];
    for (uint32_t i = 0; i < 2; ++i) bindings[i] = makeStorageBinding(i);

    mUpdateInstancesPipeline = pipelines->createComputePipeline
    (
        shaderDir + "updateInstances.comp.spv",
        bindings,
        2,
        sizeof(float) * 4
    );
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
        step();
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
    if (!mTreeBuilder->buildTree(mCpuAtoms, mBox)) return false;
    end = std::chrono::steady_clock::now();
    printf("buildTree():             %lfms\n", std::chrono::duration<double, std::milli>(end - start).count());

    start = std::chrono::steady_clock::now();
    if (!buildBuffers()) return false;
    end = std::chrono::steady_clock::now();
    printf("buildBuffers():          %lfms\n", std::chrono::duration<double, std::milli>(end - start).count());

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
    const float rStandard = 0.05f;
    const float rMax2     = boxDim * boxDim * 1.f / 16;

    mParameter->box.store(box, std::memory_order_relaxed);
    mCpuAtoms.clear();
    mCpuAtoms.resize(nAtoms);

    // Die Verteilungen einmal anlegen statt pro Atom und Versuch.
    std::normal_distribution<float> distX(0.f, box.x * rStandard);
    std::normal_distribution<float> distY(0.f, box.y * rStandard);
    std::normal_distribution<float> distZ(0.f, box.z * rStandard);
    //std::normal_distribution<float> distM(1.f, 1.f);

    // mRandom ist nicht threadsicher, deshalb bleibt die Erzeugung seriell.
    for (int i = 0; i < int(nAtoms); ++i)
    {
        while (true)
        {
            const vec3 p{distX(mRandom), distY(mRandom), distZ(mRandom)};

            if (dot(p, p) < rMax2)
            {
                mCpuAtoms[i].pos  = p;
                mCpuAtoms[i].mass = 1.f; //std::max(distM(mRandom), 1.f);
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

void Simulator::step()
{
    // Parameter koennen sich zur Laufzeit aendern.
    mTheta = mParameter->theta.load(std::memory_order_relaxed);
    mDt    = mParameter->dt.load(std::memory_order_relaxed);

    mTreeBuilder->buildTree(mGpuAtoms, mTreeBuilder->atomCount(), mBox);

    firstIntegral();

    // center of mass
    mAverager->calculate
    (
        mNextGpuAtoms, 
        mGpuBranches, 
        mTreeBuilder->branchCount(), 
        mTreeBuilder->gpuLevels(), 
        mTreeBuilder->levelCount()
    );

    const int maxIterations = 100;
    float oldError          = 1e5f;

    int iteration = 0;
    for (; iteration < maxIterations; ++iteration)
    {
        mEnerGrad->calculate
        (
            mNextGpuAtoms, 
            mTreeBuilder->atomCount(), 
            mGpuBranches,
            mTreeBuilder->branchCount(),
            mBox, 
            mTheta
        );

        secondIntegral();

        mAverager->calculate
        (
            mNextGpuAtoms, 
            mGpuBranches, 
            mTreeBuilder->branchCount(), 
            mTreeBuilder->gpuLevels(), 
            mTreeBuilder->levelCount()
        );

        const float error = reduceMaxError();

        if (error < 1e-5f || std::fabs(error - oldError) < 1e-5f) break;

        oldError = error;
    }

    //printf("Iterationr: %5d ", iteration);

    integrateVelocities();

    std::swap(mGpuAtoms, mNextGpuAtoms);
}
//----------------------------------------------------------------------------------------------------------------------