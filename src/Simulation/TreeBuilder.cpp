#include "TreeBuilder.h"

#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/VulkanEngine.h"
#include "Gpu/ComputeContext.h" // IWYU pragma: keep
#include "Math/Math.h"
#include "Simulation/Structures.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace { //----------------------------------------------------------------------------------------------------------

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

TreeBuilder::TreeBuilder(VulkanEngine* engine)
: mEngine(engine)
, mLevels(engine->bufferFactory())
, mOrders(engine->bufferFactory())
, mSortPos(engine->bufferFactory())
, mDispatchArgs(engine->bufferFactory())
, mBranchAlloc(engine->bufferFactory())
{
    assert(engine != nullptr);

    mCompute = mEngine->computeContext();

    assert(mCompute != nullptr);

    auto* factory = mEngine->bufferFactory();

    assert(factory != nullptr);

    createPipelines();
}
//----------------------------------------------------------------------------------------------------------------------

TreeBuilder::~TreeBuilder()
{
    mLevelPipeline.reset(nullptr);
    mPreparePipeline.reset(nullptr);
    mSortPipeline.reset(nullptr);

    mCompute = nullptr;
    mEngine  = nullptr;
}
//----------------------------------------------------------------------------------------------------------------------

void TreeBuilder::createPipelines()
{
    auto* pipelines = mEngine->pipelineFactory();
    const std::string& shaderDir = mEngine->renderShaderDir();

    VkDescriptorSetLayoutBinding bindings[6];
    for (uint32_t i = 0; i < 6; ++i) bindings[i] = makeStorageBinding(i);

    mLevelPipeline = pipelines->createComputePipeline
    (
        shaderDir + "treeBuildLevel.comp.spv",
        bindings,
        6,
        3 * sizeof(uint32_t)
    );

    VkDescriptorSetLayoutBinding prepareBindings[3];
    for (uint32_t i = 0; i < 3; ++i) prepareBindings[i] = makeStorageBinding(i);

    mPreparePipeline = pipelines->createComputePipeline
    (
        shaderDir + "treePrepareLevel.comp.spv",
        prepareBindings,
        3,
        sizeof(uint32_t)
    );

    VkDescriptorSetLayoutBinding sortBindings[3];
    for (uint32_t i = 0; i < 3; ++i) sortBindings[i] = makeStorageBinding(i);

    mSortPipeline = pipelines->createComputePipeline
    (
        shaderDir + "treeSortAtoms.comp.spv",
        sortBindings,
        3,
        sizeof(uint32_t)
    );

    assert(mLevelPipeline != nullptr);
    assert(mPreparePipeline != nullptr);
    assert(mSortPipeline != nullptr);
}
//----------------------------------------------------------------------------------------------------------------------

bool TreeBuilder::buildTree
(
    const std::vector<Atom>& atoms,
    const Gpu::Buffer&       atomsOut,
    const Gpu::Buffer&       branches,
    const Math::vec3&        box
)
{
    if (atoms.empty()) return false;

    // Einmaliger Host-Upload: der Staging-Buffer lebt nur fuer diesen Build
    // und wird danach wieder freigegeben. Alle weiteren Builds lesen direkt
    // aus dem Simulator-Buffer.
    Atoms staging(mEngine->bufferFactory());

    if (!staging.allocate(atoms.size())) return false;

    std::memcpy(staging.data(), atoms.data(), staging.bytes());

    return buildTreeImpl(uint32_t(atoms.size()), box, staging.bufferRef(), atomsOut, branches);
}
//----------------------------------------------------------------------------------------------------------------------

bool TreeBuilder::buildTree
(
    const Gpu::Buffer& atomsIn,
    const Gpu::Buffer& atomsOut,
    const Gpu::Buffer& branches,
    uint32_t           atomCount,
    const Math::vec3&  box
)
{
    return buildTreeImpl(atomCount, box, atomsIn, atomsOut, branches);
}
//----------------------------------------------------------------------------------------------------------------------

bool TreeBuilder::buildTreeImpl
(
    uint32_t           atomCount,
    const Math::vec3&  box,
    const Gpu::Buffer& atomsIn,
    const Gpu::Buffer& atomsOut,
    const Gpu::Buffer& branches
)
{
    if (atomCount == 0) return false;

    if (atomsIn.buffer  == VK_NULL_HANDLE ||
        atomsOut.buffer == VK_NULL_HANDLE ||
        branches.buffer == VK_NULL_HANDLE)
    {
        return false;
    }

    // Der Root wird vom Host geschrieben; dafuer muss der Branch-Buffer
    // host-sichtbar (und damit gemappt) sein.
    if (branches.mappedMemory == nullptr)
    {
        fprintf(stderr, "TreeBuilder: branch buffer is not host-visible\n");
        return false;
    }

    // ---- Scratch-Buffer ---------------------------------------------------
    if (!mLevels.allocate(MaxLevels)) return false;
    mLevels[0] = Level{0u, 1u};
    mLevelCount   = 0;
    mDeepestLevel = 0;

    if (!mOrders.allocate(2u * atomCount)) return false;
    if (!mSortPos.allocate(atomCount))     return false;
    if (!mDispatchArgs.allocate(3))        return false;
    if (!mBranchAlloc.allocate(1))         return false;

    // Der naechste freie Branch-Index. 0 ist der Root; die GPU vergibt die
    // Kind-Indizes per atomarem Add auf diesen Zaehler.
    mBranchAlloc[0] = 1u;

    // Root hat genau eine Workgroup.
    mDispatchArgs[0] = 1u;
    mDispatchArgs[1] = 1u;
    mDispatchArgs[2] = 1u;

    // ---- Branch-Buffer ----------------------------------------------------
    const uint32_t branchCapacity = uint32_t(branches.size / sizeof(GpuBranch));

    if (branchCapacity < atomCount + 1u)
    {
        fprintf(stderr, "TreeBuilder: branch buffer too small (%u < %u)\n",
                branchCapacity, atomCount + 1u);
        return false;
    }

    const float baseLength = std::max(std::max(box.x, box.y), box.z);

    GpuBranch root;
    root.px           = 0.f;
    root.py           = 0.f;
    root.pz           = 0.f;
    root.mass         = 0.f;
    root.boxLength    = baseLength;
    root.atomsOffset  = 0u;
    root.atomsSize    = atomCount;
    root.branchOffset = 1u;
    root.octantMask   = 0u;
    root.parent       = IndexMask;
    static_cast<GpuBranch*>(branches.mappedMemory)[0] = root;

    mAtomCount   = atomCount;
    mBranchCount = 1u;

    // ---- Descriptor-Sets --------------------------------------------------
    bool valid = mCompute->setStorageBuffer(*mLevelPipeline,   0, atomsIn.buffer)       &&
                 mCompute->setStorageBuffer(*mLevelPipeline,   1, mOrders.buffer())       &&
                 mCompute->setStorageBuffer(*mLevelPipeline,   2, branches.buffer)        &&
                 mCompute->setStorageBuffer(*mLevelPipeline,   3, mBranchAlloc.buffer())  &&
                 mCompute->setStorageBuffer(*mLevelPipeline,   4, mLevels.buffer())       &&
                 mCompute->setStorageBuffer(*mLevelPipeline,   5, mSortPos.buffer())      &&
                 mCompute->setStorageBuffer(*mPreparePipeline, 0, mLevels.buffer())       &&
                 mCompute->setStorageBuffer(*mPreparePipeline, 1, mBranchAlloc.buffer())  &&
                 mCompute->setStorageBuffer(*mPreparePipeline, 2, mDispatchArgs.buffer()) &&
                 mCompute->setStorageBuffer(*mSortPipeline,    0, atomsIn.buffer)         &&
                 mCompute->setStorageBuffer(*mSortPipeline,    1, atomsOut.buffer)        &&
                 mCompute->setStorageBuffer(*mSortPipeline,    2, mSortPos.buffer());

    if (!valid) return false;

    // Alle Ebenen in einen Command-Buffer: Die Workgroup-Anzahl der naechsten
    // Ebene steht erst nach dem aktuellen Pass fest. Deshalb wird sie per
    // indirektem Dispatch aus dem Args-Buffer gelesen und von einem winzigen
    // Prepare-Pass geschrieben. Nur am Ende wird einmal auf das Fence
    // gewartet.
    if (!mCompute->begin()) return false;

    uint32_t readBase  = 0u;
    uint32_t writeBase = atomCount;

    for (uint32_t l = 0; l < MaxLevels - 1u; ++l)
    {
        const uint32_t levelPush[3] = {l, readBase, writeBase};

        mCompute->bind(*mLevelPipeline);
        mCompute->push(levelPush, sizeof(levelPush));
        mCompute->dispatchIndirect(mDispatchArgs.buffer());
        mCompute->computeBarrier();

        mCompute->bind(*mPreparePipeline);
        mCompute->push(&l, sizeof(l));
        mCompute->dispatch(1);
        mCompute->prepareBarrier();

        std::swap(readBase, writeBase);
    }

    // Atome in Baumordnung bringen. sortPos wurde fuer jedes Atom spaetestens
    // in dem Level geschrieben, in dem es in einem Leaf-Oktanten landet.
    mCompute->computeBarrier();

    const uint32_t sortPush[1] = {atomCount};

    mCompute->bind(*mSortPipeline);
    mCompute->push(sortPush, sizeof(sortPush));
    mCompute->dispatch((atomCount + WorkGroubSize - 1u) / WorkGroubSize);

    if (!mCompute->submitAndWait()) return false;

    const uint32_t branchCount = mBranchAlloc[0];

    if (branchCount > branchCapacity)
    {
        fprintf(stderr, "TreeBuilder: branch capacity exceeded (%u > %u)\n",
                branchCount, branchCapacity);
        return false;
    }

    mBranchCount = branchCount;

    uint32_t levels = 0;

    for (uint32_t l = 0; l < MaxLevels; ++l)
    {
        if (mLevels[l].begin == mLevels[l].end) break;
        ++levels;
    }

    mLevelCount   = levels;
    mDeepestLevel = (levels > 0u) ? levels - 1u : 0u;

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
