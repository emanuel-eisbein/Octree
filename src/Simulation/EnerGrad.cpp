#include "EnerGrad.h"

#include "Gpu/ComputeContext.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/VulkanEngine.h"
#include "Simulation/Structures.h"

#include <cassert>

namespace { //----------------------------------------------------------------------------------------------------------

// Muss exakt zum Push-Constant-Block in enerGrad.comp passen.
struct EnerGradPush
{
    uint32_t atomCount;
    float    theta;
    float    boxX;
    float    boxY;
    float    boxZ;
};
static_assert(sizeof(EnerGradPush) == 20, "EnerGradPush must match enerGrad.comp");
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

EnerGrad::EnerGrad(VulkanEngine* engine)
: mEngine(engine)
{
    assert(engine != nullptr);

    mCompute = mEngine->computeContext();

    assert(mCompute != nullptr);

    createPipelines();
}
//----------------------------------------------------------------------------------------------------------------------

EnerGrad::~EnerGrad()
{
    mPipeline.reset(nullptr);

    mCompute = nullptr;
    mEngine  = nullptr;
}
//----------------------------------------------------------------------------------------------------------------------

void EnerGrad::createPipelines()
{
    auto* pipelines = mEngine->pipelineFactory();
    const std::string& shaderDir = mEngine->renderShaderDir();

    VkDescriptorSetLayoutBinding bindings[2];
    for (uint32_t i = 0; i < 2; ++i) bindings[i] = makeStorageBinding(i);

    mPipeline = pipelines->createComputePipeline
    (
        shaderDir + "enerGrad.comp.spv",
        bindings,
        2,
        sizeof(EnerGradPush)
    );

    assert(mPipeline != nullptr);
}
//----------------------------------------------------------------------------------------------------------------------

bool EnerGrad::calculate
(
    const Gpu::Buffer& atoms,
    uint32_t           atomCount,
    const Gpu::Buffer& branches,
    uint32_t           branchCount,
    const Math::vec3&  box,
    float              theta
)
{
    if (mCompute == nullptr || !mCompute->isValid()) return false;
    if (atoms.buffer == VK_NULL_HANDLE || branches.buffer == VK_NULL_HANDLE) return false;
    if (atomCount == 0u || branchCount == 0u) return false;

    // Die Descriptor-Sets gehoeren der Pipeline; nach dem letzten Fence darf
    // umgebunden werden. Das passiert einmal pro Baum, nicht pro Atom.
    if (!mCompute->setStorageBuffer(*mPipeline, 0, atoms.buffer) ||
        !mCompute->setStorageBuffer(*mPipeline, 1, branches.buffer))
    {
        return false;
    }

    const EnerGradPush push
    {
        atomCount,
        theta,
        box.x,
        box.y,
        box.z
    };

    if (!mCompute->begin()) return false;

    mCompute->bind(*mPipeline);
    mCompute->push(&push, sizeof(push));
    mCompute->dispatch((atomCount + WorkGroubSize - 1u) / WorkGroubSize);

    return mCompute->submitAndWait();
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
