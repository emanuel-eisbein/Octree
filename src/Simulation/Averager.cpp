#include "Averager.h"

#include "Gpu/BufferFactory.h"
#include "Gpu/ComputeContext.h" // IWYU pragma: keep
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/VulkanEngine.h"
#include "Simulation/Structures.h"

#include <cassert>
#include <cstdio>

namespace { //----------------------------------------------------------------------------------------------------------

// Muss exakt zum Push-Constant-Block in averager.comp passen.
struct AveragerPush
{
    uint32_t begin;
    uint32_t end;
};
static_assert(sizeof(AveragerPush) == 8, "AveragerPush must match averager.comp");
//----------------------------------------------------------------------------------------------------------------------

// Muss exakt zu den Push-Constant-Bloecken in reduceMaxError.comp und
// reduceMaxAcceleration.comp passen.
struct ReducePush
{
    uint32_t atomCount;
};
static_assert(sizeof(ReducePush) == 4, "ReducePush must match the reduction shaders");
//----------------------------------------------------------------------------------------------------------------------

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

} // namespace ---------------------------------------------------------------------------------------------------------

namespace Simulation { //-----------------------------------------------------------------------------------------------

Averager::Averager(VulkanEngine* engine)
: mEngine(engine)
{
    assert(engine != nullptr);

    mCompute = mEngine->computeContext();

    assert(mCompute != nullptr);

    createBuffers();
    createPipelines();
}
//----------------------------------------------------------------------------------------------------------------------

Averager::~Averager()
{
    mPipeline.reset(nullptr);
    mReduceMaxErrorPipeline.reset(nullptr);
    mReduceMaxAccelerationPipeline.reset(nullptr);

    if (mEngine != nullptr)
    {
        auto* factory = mEngine->bufferFactory();

        factory->destroyBuffer(&mMaxAcceleration);
        factory->destroyBuffer(&mMaxError);
    }

    mCompute = nullptr;
    mEngine  = nullptr;
}
//----------------------------------------------------------------------------------------------------------------------

void Averager::createBuffers()
{
    auto* factory = mEngine->bufferFactory();

    assert(factory != nullptr);

    // Ein float, host-sichtbar und coherent: der Simulator-Thread liest das
    // Reduktionsergebnis nach dem Fence direkt aus dem Mapping.
    const VkBufferUsageFlags    resultUsage  = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    const VkMemoryPropertyFlags resultMemory = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    if (!factory->createBuffer(sizeof(float), resultUsage, resultMemory, &mMaxError) ||
        !factory->createBuffer(sizeof(float), resultUsage, resultMemory, &mMaxAcceleration))
    {
        fprintf(stderr, "Averager: could not create the reduction result buffers\n");
    }
}
//----------------------------------------------------------------------------------------------------------------------

void Averager::createPipelines()
{
    auto* pipelines = mEngine->pipelineFactory();
    const std::string& shaderDir = mEngine->renderShaderDir();

    VkDescriptorSetLayoutBinding bindings[2];
    for (uint32_t i = 0; i < 2; ++i) bindings[i] = makeStorageBinding(i);

    mPipeline = pipelines->createComputePipeline
    (
        shaderDir + "averager.comp.spv",
        bindings,
        2,
        sizeof(AveragerPush)
    );

    mReduceMaxErrorPipeline = pipelines->createComputePipeline
    (
        shaderDir + "reduceMaxError.comp.spv",
        bindings,
        2,
        sizeof(ReducePush)
    );

    mReduceMaxAccelerationPipeline = pipelines->createComputePipeline
    (
        shaderDir + "reduceMaxAcceleration.comp.spv",
        bindings,
        2,
        sizeof(ReducePush)
    );

    assert(mPipeline                    != nullptr);
    assert(mReduceMaxErrorPipeline      != nullptr);
    assert(mReduceMaxAccelerationPipeline != nullptr);
}
//----------------------------------------------------------------------------------------------------------------------

bool Averager::calculateCenterOfMass
(
    const Gpu::Buffer& atoms,
    const Gpu::Buffer& branches,
    uint32_t           branchCount,
    const Gpu::Buffer& levels,
    uint32_t           levelCount
)
{
    if (mCompute == nullptr || !mCompute->isValid()) return false;
    if (atoms.buffer == VK_NULL_HANDLE || branches.buffer == VK_NULL_HANDLE ||
        levels.buffer == VK_NULL_HANDLE || levels.mappedMemory == nullptr)
    {
        return false;
    }

    if (branchCount == 0u || levelCount == 0u) return false;

    // Ebenen liegen host-sichtbar (GpuArray). Der Baum-Build ist bereits
    // abgeschlossen, deshalb kann der Host die Ranges hier gefahrlos lesen.
    const Level* levelData = static_cast<const Level*>(levels.mappedMemory);

    if (!mCompute->setStorageBuffer(*mPipeline, 0, atoms.buffer) ||
        !mCompute->setStorageBuffer(*mPipeline, 1, branches.buffer))
    {
        return false;
    }

    if (!mCompute->begin()) return false;

    // Von der tiefsten Ebene (reine Leaf-Branches) bis zum Root. Ein Thread
    // pro Branch; zwischen zwei Ebenen macht die Barriere die eben
    // geschriebenen Kind-Massen/COM fuer die naechste Ebene sichtbar.
    for (int l = int(levelCount) - 1; l >= 0; --l)
    {
        const Level level = levelData[l];

        if (level.begin >= level.end || level.end > branchCount) continue;

        const uint32_t count = level.end - level.begin;
        const AveragerPush push{level.begin, level.end};

        mCompute->computeBarrier();

        mCompute->bind(*mPipeline);
        mCompute->push(&push, sizeof(push));
        mCompute->dispatch((count + WorkGroubSize - 1u) / WorkGroubSize);
    }

    return mCompute->submitAndWait();
}
//----------------------------------------------------------------------------------------------------------------------

float Averager::maxError(const Gpu::Buffer& errors, uint32_t atomCount)
{
    if (mCompute == nullptr || !mCompute->isValid()) return 0.f;
    if (atomCount == 0u || errors.buffer == VK_NULL_HANDLE) return 0.f;

    const ReducePush push{atomCount};

    if (!mCompute->setStorageBuffer(*mReduceMaxErrorPipeline, 0, errors.buffer) ||
        !mCompute->setStorageBuffer(*mReduceMaxErrorPipeline, 1, mMaxError.buffer))
    {
        fprintf(stderr, "Averager::maxError: could not bind the buffers\n");
        return 0.f;
    }

    if (!mCompute->begin()) return 0.f;

    mCompute->bind(*mReduceMaxErrorPipeline);
    mCompute->push(&push, sizeof(push));
    mCompute->dispatch(1);

    if (!mCompute->submitAndWait())
    {
        fprintf(stderr, "Averager::maxError: dispatch failed\n");
        return 0.f;
    }

    if (mMaxError.mappedMemory == nullptr) return 0.f;

    // HOST_COHERENT: nach dem Fence ist der Shader-Wert direkt lesbar.
    return *static_cast<const float*>(mMaxError.mappedMemory);
}
//----------------------------------------------------------------------------------------------------------------------

float Averager::maxAcceleration(const Gpu::Buffer& atoms, uint32_t atomCount)
{
    if (mCompute == nullptr || !mCompute->isValid()) return 0.f;
    if (atomCount == 0u || atoms.buffer == VK_NULL_HANDLE) return 0.f;

    const ReducePush push{atomCount};

    if (!mCompute->setStorageBuffer(*mReduceMaxAccelerationPipeline, 0, atoms.buffer) ||
        !mCompute->setStorageBuffer(*mReduceMaxAccelerationPipeline, 1, mMaxAcceleration.buffer))
    {
        fprintf(stderr, "Averager::maxAcceleration: could not bind the buffers\n");
        return 0.f;
    }

    if (!mCompute->begin()) return 0.f;

    mCompute->bind(*mReduceMaxAccelerationPipeline);
    mCompute->push(&push, sizeof(push));
    mCompute->dispatch(1);

    if (!mCompute->submitAndWait())
    {
        fprintf(stderr, "Averager::maxAcceleration: dispatch failed\n");
        return 0.f;
    }

    if (mMaxAcceleration.mappedMemory == nullptr) return 0.f;

    return *static_cast<const float*>(mMaxAcceleration.mappedMemory);
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
