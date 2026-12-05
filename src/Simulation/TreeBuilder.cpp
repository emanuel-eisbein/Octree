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
, mAtoms(engine->bufferFactory())
, mSortedAtoms(engine->bufferFactory())
, mLevels(engine->bufferFactory())
, mOrders(engine->bufferFactory())
, mSortPos(engine->bufferFactory())
, mDispatchArgs(engine->bufferFactory())
, mBranchAlloc(engine->bufferFactory())
, mBranches(engine->bufferFactory())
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

bool TreeBuilder::buildTree(const std::vector<Atom>& atoms, const Math::vec3& box)
{
    return buildTreeImpl(uint32_t(atoms.size()), box, &atoms, nullptr);
}
//----------------------------------------------------------------------------------------------------------------------

bool TreeBuilder::buildTree(const Gpu::Buffer& atoms, uint32_t atomCount, const Math::vec3& box)
{
    return buildTreeImpl(atomCount, box, nullptr, &atoms);
}
//----------------------------------------------------------------------------------------------------------------------

bool TreeBuilder::buildTreeImpl
(
    uint32_t             atomCount,
    const Math::vec3&    box,
    const std::vector<Atom>* hostAtoms,
    const Gpu::Buffer*   deviceAtoms
)
{
    if (atomCount == 0) return false;

    if (hostAtoms != nullptr && hostAtoms->size() != atomCount) return false;
    if (hostAtoms == nullptr && (deviceAtoms == nullptr || deviceAtoms->buffer == VK_NULL_HANDLE))
    {
        return false;
    }

    // ---- Buffers ----------------------------------------------------------
    if (!mAtoms.allocate(atomCount))       return false;
    if (!mSortedAtoms.allocate(atomCount)) return false;

    if (hostAtoms != nullptr)
    {
        std::memcpy(mAtoms.data(), hostAtoms->data(), mAtoms.bytes());
    }
    else if (deviceAtoms != nullptr)
    {
        // Die Atome liegen bereits auf der GPU (z. B. aus dem vorherigen
        // Simulationsschritt). Sie muessen trotzdem in den internen
        // Arbeitsbuffer kopiert werden, weil der Baum-Build mAtoms liest und
        // der Aufrufer-Buffer unveraendert bleiben soll.
        auto* factory = mEngine->bufferFactory();

        const VkFlags accessFlags = VK_ACCESS_SHADER_READ_BIT   |
                                    VK_ACCESS_SHADER_WRITE_BIT  |
                                    VK_ACCESS_TRANSFER_READ_BIT |
                                    VK_ACCESS_TRANSFER_WRITE_BIT;

        if (!factory->copyBuffer
        (
            deviceAtoms->buffer,
            mAtoms.buffer(),
            VkDeviceSize(atomCount) * sizeof(Atom),
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_ACCESS_SHADER_WRITE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
            accessFlags,
            mEngine->computeQueue(),
            mEngine->computeQueueFamilyIndex()
        ))
        {
            return false;
        }
    }

    if (!mLevels.allocate(MaxLevels)) return false;
    mLevels[0] = Level{0u, 1u};
    mLevelCount  = 0;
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

    if (!mBranches.allocate(atomCount + 1u)) return false;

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
    root.isBranchMask = 0u;
    root.parent       = IndexMask;
    for (uint32_t o = 0; o < 8; ++o) root.atomOffsets[o] = 0u;
    mBranches[0] = root;

    mAtomCount   = atomCount;
    mBranchCount = 1u;

    // ---- Descriptor-Sets --------------------------------------------------
    bool valid = mCompute->setStorageBuffer(*mLevelPipeline,   0, mAtoms.buffer())        &&
                 mCompute->setStorageBuffer(*mLevelPipeline,   1, mOrders.buffer())       &&
                 mCompute->setStorageBuffer(*mLevelPipeline,   2, mBranches.buffer())     &&
                 mCompute->setStorageBuffer(*mLevelPipeline,   3, mBranchAlloc.buffer())  &&
                 mCompute->setStorageBuffer(*mLevelPipeline,   4, mLevels.buffer())       &&
                 mCompute->setStorageBuffer(*mLevelPipeline,   5, mSortPos.buffer())      &&
                 mCompute->setStorageBuffer(*mPreparePipeline, 0, mLevels.buffer())       &&
                 mCompute->setStorageBuffer(*mPreparePipeline, 1, mBranchAlloc.buffer())  &&
                 mCompute->setStorageBuffer(*mPreparePipeline, 2, mDispatchArgs.buffer()) &&
                 mCompute->setStorageBuffer(*mSortPipeline,    0, mAtoms.buffer())        &&
                 mCompute->setStorageBuffer(*mSortPipeline,    1, mSortedAtoms.buffer())  &&
                 mCompute->setStorageBuffer(*mSortPipeline,    2, mSortPos.buffer());

    if (!valid) return false;

    //auto start = std::chrono::steady_clock::now();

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
    mCompute->dispatch((atomCount + 127u) / 128u);

    if (!mCompute->submitAndWait()) return false;

    const uint32_t branchCount = mBranchAlloc[0];

    if (branchCount > mBranches.size())
    {
        fprintf(stderr, "TreeBuilder: branch capacity exceeded (%u > %u)\n",
                branchCount, mBranches.size());
        return false;
    }

    mBranchCount = branchCount;

    uint32_t levels = 0;

    for (uint32_t l = 0; l < MaxLevels; ++l)
    {
        if (mLevels[l].begin == mLevels[l].end) break;
        ++levels;
    }

    mLevelCount  = levels;
    mDeepestLevel = (levels > 0u) ? levels - 1u : 0u;

    //auto end = std::chrono::steady_clock::now();
    //printf("gpu build: %lfms\n", std::chrono::duration<double, std::milli>(end - start).count());

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
