#include "Simulation/Atom2OctantPass.h"

#include "Gpu/ComputeContext.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/VulkanEngine.h"

#include <cstdint>
#include <cstdio>

namespace Simulation { //-----------------------------------------------------------------------------------------------

Atom2OctantPass::Atom2OctantPass(VulkanEngine* engine) noexcept: mEngine(engine)
{
    assert (mEngine != nullptr |&& mEngine->pipelineFactory() != nullptr);

    // Set 0, Binding 0 = Atome (Storage, lesen + schreiben).
    VkDescriptorSetLayoutBinding binding = {};
    auto* factory = mEngine->pipelineFactory() ;

    binding.binding         = 0;
    binding.descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    binding.descriptorCount = 1;
    binding.stageFlags      = VK_SHADER_STAGE_COMPUTE_BIT;

    mPipeline = factory->createComputePipeline
    (
        mEngine->renderShaderDir() + "atoms2Octant.comp.spv",
        &binding,
        1,
        sizeof(Atom2OctantPush)
    );

    if (mPipeline == nullptr)
    {
        fprintf(stderr, "Atom2OctantPass: could not create the compute pipeline\n");
    }
}
//----------------------------------------------------------------------------------------------------------------------

Atom2OctantPass::~Atom2OctantPass() = default;
//----------------------------------------------------------------------------------------------------------------------

bool Atom2OctantPass::run
(
    const Gpu::Buffer& atoms,
    uint32_t           atomCount,
    uint32_t           rootId,
    const Math::vec3&  center
)
{
    Gpu::ComputeContext* compute = (mEngine != nullptr) ? mEngine->computeContext() : nullptr;

    if (mPipeline == nullptr || compute == nullptr || !compute->isValid())
    {
        fprintf(stderr, "Atom2OctantPass: pipeline or compute context is missing\n");
        return false;
    }

    if (atoms.buffer == VK_NULL_HANDLE || atomCount == 0)
    {
        fprintf(stderr, "Atom2OctantPass: atom buffer is empty\n");
        return false;
    }

    // Descriptor-Set einmal pro Aufruf schreiben. Das ist erlaubt, weil
    // submitAndWait() des vorherigen Aufrufs bereits zurueckgekehrt ist.
    if (!compute->setStorageBuffer(*mPipeline, 0, atoms.buffer))
    {
        fprintf(stderr, "Atom2OctantPass: could not bind the atom buffer\n");
        return false;
    }

    if (!compute->begin())
    {
        return false;
    }

    compute->bind(*mPipeline);

    const Atom2OctantPush push{center.x, center.y, center.z, atomCount, rootId};
    compute->push(&push, sizeof(push));

    // Aufrunden: Bei 100000 Atomen und 64 Invocations pro Gruppe sind das
    // 1563 Gruppen. Die letzte Gruppe hat 32 ungenutzte Invocations; der
    // Shader filtert sie ueber atomCount heraus.
    compute->dispatch((atomCount + kLocalSize - 1) / kLocalSize);

    if (!compute->submitAndWait())
    {
        fprintf(stderr, "Atom2OctantPass: dispatch failed\n");
        return false;
    }

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
