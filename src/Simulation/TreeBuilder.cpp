#include "TreeBuilder.h"

#include "Gpu/BufferFactory.h"
#include "Gpu/ComputeContext.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/VulkanEngine.h"
#include "Math/Math.h"
#include "Simulation/Structures.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vulkan/vulkan_core.h>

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

TreeBuilder::TreeBuilder(const std::vector<Atom>& atoms, VulkanEngine* engine)
: mEngine(engine)
, mNatoms(uint32_t(atoms.size()))
{
    if (mEngine == nullptr || mNatoms == 0) return;

    mCompute = mEngine->computeContext();

    if (mCompute == nullptr || !mCompute->isValid() ||
        mEngine->bufferFactory() == nullptr ||
        mEngine->pipelineFactory() == nullptr)
    {
        return;
    }

    if (!createPipelines() || !createBuffers(atoms))
    {
        releaseResources();
        return;
    }

    mIsValid = true;
}
//----------------------------------------------------------------------------------------------------------------------

TreeBuilder::~TreeBuilder()
{
    releaseResources();

    mCompute = nullptr;
    mEngine  = nullptr;
}
//----------------------------------------------------------------------------------------------------------------------

bool TreeBuilder::createPipelines()
{
    auto* pipelines = mEngine->pipelineFactory();
    const std::string& shaderDir = mEngine->renderShaderDir();

    // Init und find benutzen dasselbe Set: Atome, Level, order, branches,
    // controls, nextOrder.
    VkDescriptorSetLayoutBinding atomBindings[6];

    for (uint32_t i = 0; i < 6; ++i)
    {
        atomBindings[i] = makeStorageBinding(i);
    }

    mInitPipeline = pipelines->createComputePipeline
    (
        shaderDir + "treeInit.comp.spv",
        atomBindings,
        6,
        0
    );

    mFindPipeline = pipelines->createComputePipeline
    (
        shaderDir + "treeFindOctant.comp.spv",
        atomBindings,
        6,
        0
    );

    // Counting hat eine Luecke bei Binding 4. Vulkan erlaubt das; die
    // Reihenfolge im Array muss aber zu den Shader-Bindings passen.
    const uint32_t countBindingIds[7] = {0, 1, 2, 3, 5, 6, 7};
    VkDescriptorSetLayoutBinding countBindings[7];

    for (uint32_t i = 0; i < 7; ++i)
    {
        countBindings[i] = makeStorageBinding(countBindingIds[i]);
    }

    mCountPipeline = pipelines->createComputePipeline
    (
        shaderDir + "treeCountChilds.comp.spv",
        countBindings,
        7,
        0
    );

    if (mInitPipeline == nullptr || mFindPipeline == nullptr || mCountPipeline == nullptr)
    {
        fprintf(stderr, "TreeBuilder: could not create the compute pipelines\n");
        return false;
    }

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

bool TreeBuilder::createBuffers(const std::vector<Atom>& atoms)
{
    auto* factory = mEngine->bufferFactory();

    if (factory == nullptr)
    {
        return false;
    }

    const VkDeviceSize atomBytes    = VkDeviceSize(mNatoms) * sizeof(Atom);
    const VkDeviceSize orderBytes   = VkDeviceSize(mNatoms) * sizeof(uint32_t);
    const VkDeviceSize levelBytes   = VkDeviceSize(kMaxLevels) * sizeof(Level);
    const VkDeviceSize controlBytes = sizeof(Controls);

    // Ein Branch hat mindestens zwei Atome; mehr als mNatoms + 1 Branches
    // koennen deshalb nie entstehen.
    mBranchCapacity = mNatoms + 1;
    const VkDeviceSize branchBytes = VkDeviceSize(mBranchCapacity) * sizeof(GpuBranch);

    // Pro Ebene gibt es hoechstens mNatoms / 2 Branches; der Root kommt
    // separat dazu.
    mCounterCapacity = mNatoms / 2u + 2u;
    const VkDeviceSize counterBytes = VkDeviceSize(mCounterCapacity) * sizeof(GpuCounters);

    const VkMemoryPropertyFlags host =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    const VkBufferUsageFlags storage =
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    const VkBufferUsageFlags storageTransfer =
        storage | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;

    std::vector<uint8_t> levelZeros(size_t(levelBytes), 0);
    std::vector<uint8_t> controlZeros(size_t(controlBytes), 0);

    const bool created =
        factory->createBuffer
        (
            atomBytes, storageTransfer, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            &mAtoms
        )
        && factory->createBuffer
        (
            orderBytes, storageTransfer, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            &mOrder
        )
        && factory->createBuffer
        (
            orderBytes, storage, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            &mNextOrder
        )
        && factory->createBuffer
        (
            levelBytes, storageTransfer, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            &mLevels
        )
        && factory->createBuffer
        (
            branchBytes, storageTransfer, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            &mBranches
        )
        && factory->createBuffer
        (
            controlBytes, storageTransfer, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            &mControls
        )
        && factory->createBuffer
        (
            counterBytes, storage, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            &mCounters
        )
        && factory->createBuffer
        (
            atomBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, host,
            &mAtomsUpload, atoms.data(), atomBytes
        )
        && factory->createBuffer
        (
            levelBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, host,
            &mLevelsUpload, levelZeros.data(), levelBytes
        )
        && factory->createBuffer
        (
            levelBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, host,
            &mLevelsReadback, levelZeros.data(), levelBytes
        )
        && factory->createBuffer
        (
            controlBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, host,
            &mControlsUpload, controlZeros.data(), controlBytes
        );

    if (!created)
    {
        fprintf(stderr, "TreeBuilder: could not create the tree buffers\n");
        return false;
    }

    mHostLevels.assign(kMaxLevels, Level{});
    mHostLevels[0] = {0u, 1u};
    mLevelCount    = 0;

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

void TreeBuilder::releaseResources()
{
    mInitPipeline.reset();
    mFindPipeline.reset();
    mCountPipeline.reset();

    auto* factory = (mEngine != nullptr) ? mEngine->bufferFactory() : nullptr;

    if (factory != nullptr)
    {
        factory->destroyBuffer(&mAtoms);
        factory->destroyBuffer(&mOrder);
        factory->destroyBuffer(&mNextOrder);
        factory->destroyBuffer(&mLevels);
        factory->destroyBuffer(&mBranches);
        factory->destroyBuffer(&mControls);
        factory->destroyBuffer(&mCounters);

        factory->destroyBuffer(&mAtomsUpload);
        factory->destroyBuffer(&mLevelsUpload);
        factory->destroyBuffer(&mLevelsReadback);
        factory->destroyBuffer(&mControlsUpload);
    }

    mNatoms          = 0;
    mBranchCapacity  = 0;
    mCounterCapacity = 0;
    mLevelCount      = 0;
    mHostLevels.clear();
    mIsValid         = false;
}
//----------------------------------------------------------------------------------------------------------------------

bool TreeBuilder::bindDescriptors()
{
    return
        mCompute->setStorageBuffer(*mInitPipeline, 0, mAtoms.buffer)     &&
        mCompute->setStorageBuffer(*mInitPipeline, 1, mLevels.buffer)    &&
        mCompute->setStorageBuffer(*mInitPipeline, 2, mOrder.buffer)     &&
        mCompute->setStorageBuffer(*mInitPipeline, 3, mBranches.buffer)  &&
        mCompute->setStorageBuffer(*mInitPipeline, 4, mControls.buffer)  &&
        mCompute->setStorageBuffer(*mInitPipeline, 5, mNextOrder.buffer) &&

        mCompute->setStorageBuffer(*mFindPipeline, 0, mAtoms.buffer)     &&
        mCompute->setStorageBuffer(*mFindPipeline, 1, mLevels.buffer)    &&
        mCompute->setStorageBuffer(*mFindPipeline, 2, mOrder.buffer)     &&
        mCompute->setStorageBuffer(*mFindPipeline, 3, mBranches.buffer)  &&
        mCompute->setStorageBuffer(*mFindPipeline, 4, mControls.buffer)  &&
        mCompute->setStorageBuffer(*mFindPipeline, 5, mNextOrder.buffer) &&

        mCompute->setStorageBuffer(*mCountPipeline, 0, mCounters.buffer) &&
        mCompute->setStorageBuffer(*mCountPipeline, 1, mLevels.buffer)   &&
        mCompute->setStorageBuffer(*mCountPipeline, 2, mBranches.buffer) &&
        mCompute->setStorageBuffer(*mCountPipeline, 3, mAtoms.buffer)    &&
        mCompute->setStorageBuffer(*mCountPipeline, 5, mOrder.buffer)    &&
        mCompute->setStorageBuffer(*mCountPipeline, 6, mNextOrder.buffer)&&
        mCompute->setStorageBuffer(*mCountPipeline, 7, mControls.buffer);
}
//----------------------------------------------------------------------------------------------------------------------

bool TreeBuilder::uploadAtoms(const std::vector<Atom>& atoms)
{
    auto* factory = mEngine->bufferFactory();
    const VkDeviceSize bytes = VkDeviceSize(mNatoms) * sizeof(Atom);

    if (factory == nullptr || mAtomsUpload.mappedMemory == nullptr)
    {
        return false;
    }

    std::memcpy(mAtomsUpload.mappedMemory, atoms.data(), size_t(bytes));

    return factory->copyBuffer
    (
        mAtomsUpload.buffer, mAtoms.buffer, bytes,
        VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_WRITE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
        mEngine->computeQueue(), mEngine->computeQueueFamilyIndex()
    );
}
//----------------------------------------------------------------------------------------------------------------------

bool TreeBuilder::uploadControls(const Controls& controls)
{
    auto* factory = mEngine->bufferFactory();

    if (factory == nullptr || mControlsUpload.mappedMemory == nullptr)
    {
        return false;
    }

    std::memcpy(mControlsUpload.mappedMemory, &controls, sizeof(controls));

    return factory->copyBuffer
    (
        mControlsUpload.buffer, mControls.buffer, sizeof(Controls),
        VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_WRITE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
        mEngine->computeQueue(), mEngine->computeQueueFamilyIndex()
    );
}
//----------------------------------------------------------------------------------------------------------------------

bool TreeBuilder::uploadLevels()
{
    auto* factory = mEngine->bufferFactory();
    const VkDeviceSize bytes = VkDeviceSize(kMaxLevels) * sizeof(Level);

    if (factory == nullptr || mLevelsUpload.mappedMemory == nullptr)
    {
        return false;
    }

    std::memcpy(mLevelsUpload.mappedMemory, mHostLevels.data(), size_t(bytes));

    return factory->copyBuffer
    (
        mLevelsUpload.buffer, mLevels.buffer, bytes,
        VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_WRITE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
        mEngine->computeQueue(), mEngine->computeQueueFamilyIndex()
    );
}
//----------------------------------------------------------------------------------------------------------------------

bool TreeBuilder::readLevels()
{
    auto* factory = mEngine->bufferFactory();
    const VkDeviceSize bytes = VkDeviceSize(kMaxLevels) * sizeof(Level);

    if (factory == nullptr || mLevelsReadback.mappedMemory == nullptr)
    {
        return false;
    }

    if (!factory->copyBuffer
    (
        mLevels.buffer, mLevelsReadback.buffer, bytes,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT,
        VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT,
        mEngine->computeQueue(), mEngine->computeQueueFamilyIndex()
    ))
    {
        return false;
    }

    std::memcpy(mHostLevels.data(), mLevelsReadback.mappedMemory, size_t(bytes));

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

bool TreeBuilder::run(const ComputePipeline& pipeline, uint32_t groupCount)
{
    if (groupCount == 0) return false;

    if (!mCompute->begin())
    {
        return false;
    }

    // Macht die Schreibzugriffe des vorherigen Submits fuer diesen Pass
    // sichtbar. Der Fence allein garantiert nur die Ausfuehrungsreihenfolge.
    mCompute->computeBarrier();

    mCompute->bind(pipeline);
    mCompute->dispatch(groupCount);

    return mCompute->submitAndWait();
}
//----------------------------------------------------------------------------------------------------------------------

Math::vec3 TreeBuilder::fitBoxToAtoms(const std::vector<Atom>& atoms)
{
    // Der Baum liegt symmetrisch um den Ursprung. Die kleinste wuerfelfoermige
    // Box, die alle Atome enthaelt, reicht fuer den Aufbau aus.
    float extent = 0.f;

    for (const Atom& atom : atoms)
    {
        extent = std::max(extent, std::fabs(atom.pos.x));
        extent = std::max(extent, std::fabs(atom.pos.y));
        extent = std::max(extent, std::fabs(atom.pos.z));
    }

    if (extent <= 0.f)
    {
        extent = 0.5f;
    }

    // Etwas Rand, damit Atome auf der Boxwand nicht durch Rundung
    // herausfallen.
    extent *= 2.f * 1.001f;

    return {extent, extent, extent};
}
//----------------------------------------------------------------------------------------------------------------------

bool TreeBuilder::buildTree(const std::vector<Atom>& atoms)
{
    return buildGpuTree(atoms);
}
//----------------------------------------------------------------------------------------------------------------------

bool TreeBuilder::buildGpuTree(const std::vector<Atom>& atoms)
{
    return buildGpuTree(atoms, fitBoxToAtoms(atoms));
}
//----------------------------------------------------------------------------------------------------------------------

bool TreeBuilder::buildGpuTree(const std::vector<Atom>& atoms, const Math::vec3& box)
{
    if (!mIsValid || mNatoms == 0 || atoms.size() != mNatoms)
    {
        return false;
    }

    if (box.x <= 0.f || box.y <= 0.f || box.z <= 0.f)
    {
        fprintf(stderr, "TreeBuilder: invalid simulation box\n");
        return false;
    }

    if (!uploadAtoms(atoms))
    {
        fprintf(stderr, "TreeBuilder: could not upload the atoms\n");
        return false;
    }

    Controls controls{};
    controls.nAtoms       = mNatoms;
    controls.currendLevel = 0;
    controls.currendOrder = 0;
    controls.boxX         = box.x;
    controls.boxY         = box.y;
    controls.boxZ         = box.z;

    if (!uploadControls(controls))
    {
        fprintf(stderr, "TreeBuilder: could not upload the controls\n");
        return false;
    }

    // Init schreibt level[0] selbst; die Host-Kopie wird danach ohnehin
    // zurueckgelesen.
    mHostLevels.assign(kMaxLevels, Level{});
    mHostLevels[0] = {0u, 1u};

    if (!uploadLevels())
    {
        fprintf(stderr, "TreeBuilder: could not upload the levels\n");
        return false;
    }

    if (!bindDescriptors())
    {
        fprintf(stderr, "TreeBuilder: could not bind the tree buffers\n");
        return false;
    }

    const uint32_t atomGroups = (mNatoms + kAtomLocalSize - 1u) / kAtomLocalSize;

    // init: Permutation, Atom::parent, Root-Branch, level[0]
    if (!run(*mInitPipeline, atomGroups))
    {
        fprintf(stderr, "TreeBuilder: init pass failed\n");
        return false;
    }

    if (!readLevels())
    {
        fprintf(stderr, "TreeBuilder: could not read the levels\n");
        return false;
    }

    uint32_t currentLevel = 0;

    // init, find octant, counting, und wieder von vorn. Der counting-Pass
    // legt level[currentLevel + 1] an. Ist die naechste Ebene leer, ist der
    // Baum fertig.
    for (;;)
    {
        if (currentLevel + 1u >= kMaxLevels)
        {
            fprintf
            (
                stderr,
                "TreeBuilder: depth limit %u reached at level %u\n",
                kMaxLevels, currentLevel
            );
            return false;
        }

        const uint32_t begin = mHostLevels[currentLevel].begin;
        const uint32_t end   = mHostLevels[currentLevel].end;

        if (end <= begin)
        {
            mLevelCount = currentLevel;
            return true;
        }

        // find octant arbeitet immer auf der aktuellen Ebene.
        controls.currendLevel = currentLevel;

        if (!uploadControls(controls))
        {
            fprintf(stderr, "TreeBuilder: could not update the controls\n");
            return false;
        }

        if (!run(*mFindPipeline, atomGroups))
        {
            fprintf(stderr, "TreeBuilder: find-octant pass failed at level %u\n", currentLevel);
            return false;
        }

        // counting vergibt die Kind-Branches atomar ab level[current].end.
        // begin und end muessen deshalb vor dem Dispatch gesetzt sein.
        mHostLevels[currentLevel + 1].begin = end;
        mHostLevels[currentLevel + 1].end   = end;

        if (!uploadLevels())
        {
            fprintf(stderr, "TreeBuilder: could not prepare the next level\n");
            return false;
        }

        if (!run(*mCountPipeline, end - begin))
        {
            fprintf(stderr, "TreeBuilder: counting pass failed at level %u\n", currentLevel);
            return false;
        }

        if (!readLevels())
        {
            fprintf(stderr, "TreeBuilder: could not read the levels\n");
            return false;
        }

        const Level& next = mHostLevels[currentLevel + 1];

        // level[next].end == level[next].begin: keine Kinder mehr.
        if (next.end == next.begin)
        {
            mLevelCount = currentLevel + 1u;
            return true;
        }

        ++currentLevel;
    }
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
