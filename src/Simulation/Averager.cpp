#include "Averager.h"

#include "Gpu/ComputeContext.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/VulkanEngine.h"
#include "Simulation/Structures.h"

#include <cassert>

namespace { //----------------------------------------------------------------------------------------------------------

// Muss exakt zum Push-Constant-Block in averager.comp passen.
struct AveragerPush
{
    uint32_t begin;
    uint32_t end;
};
static_assert(sizeof(AveragerPush) == 8, "AveragerPush must match averager.comp");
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

    createPipelines();
}
//----------------------------------------------------------------------------------------------------------------------

Averager::~Averager()
{
    mPipeline.reset(nullptr);

    mCompute = nullptr;
    mEngine  = nullptr;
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

    assert(mPipeline != nullptr);
}
//----------------------------------------------------------------------------------------------------------------------

bool Averager::calculate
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

} // namespace Simulation ----------------------------------------------------------------------------------------------
