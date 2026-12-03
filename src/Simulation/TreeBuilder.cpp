#include "TreeBuilder.h"

#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/VulkanEngine.h"
#include "Gpu/ComputeContext.h"
#include "Math/Math.h"
#include "Simulation/Structures.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <chrono>
#include <array>
#include <omp.h>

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
, mLevels(engine->bufferFactory())
, mOrders(engine->bufferFactory())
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
    mFindPipeline.reset(nullptr);

    mCompute = nullptr;
    mEngine  = nullptr;
}
//----------------------------------------------------------------------------------------------------------------------

void TreeBuilder::createPipelines()
{
    auto* pipelines = mEngine->pipelineFactory();
    const std::string& shaderDir = mEngine->renderShaderDir();

    VkDescriptorSetLayoutBinding atomBindings[4];
    for (uint32_t i = 0; i < 4; ++i) atomBindings[i] = makeStorageBinding(i);

    mFindPipeline = pipelines->createComputePipeline
    (
        shaderDir + "treeFindOctant.comp.spv",
        atomBindings,
        3,
        sizeof(uint32_t)
    );

    assert(mFindPipeline != nullptr);
}
//----------------------------------------------------------------------------------------------------------------------

bool TreeBuilder::buildTree(const std::vector<Atom>& atoms, const Math::vec3& box)
{
    // allocate buffers
    mAtoms.allocate(atoms.size());
    std::memcpy(mAtoms.data(), atoms.data(), mAtoms.bytes());

    mLevels.allocate(MaxLevels);
    mLevels[0].begin = 0;
    mLevels[0].end   = 1;

    mOrders.allocate(uint32_t(atoms.size()));
    for (uint32_t i = 0; i < mOrders.size(); ++i) mOrders[i] = i;

    mBranches.allocate(uint32_t(atoms.size()));

    bool valid = mCompute->setStorageBuffer(*mFindPipeline, 0, mAtoms.buffer())     &&
                 mCompute->setStorageBuffer(*mFindPipeline, 1, mOrders.buffer())    &&
                 mCompute->setStorageBuffer(*mFindPipeline, 2, mBranches.buffer());

    // TODO clean up
    if(!valid) return false;

    //TODO on Gpu
    // init
    for (uint32_t i = 0; i < mAtoms.size(); ++i) mAtoms[i].parent = 0;


    const Math::vec3 boxOffset  = -box * 0.5f;
    const float      baseLength = std::max(std::max(box.x, box.y), box.z);
    
    mBranches[0].px = 0.f;
    mBranches[0].py = 0.f;
    mBranches[0].pz = 0.f;
    mBranches[0].mass = 0.f;
    mBranches[0].boxLength = baseLength;
    mBranches[0].atomsOffset = 0;
    mBranches[0].atomsSize   = mAtoms.size();
    mBranches[0].branchOffset = 1;
    mBranches[0].isBranchMask = 0;
    mBranches[0].parent = IndexMask;
    
    for (auto l = 0; l < MaxLevels - 1; ++l) 
    {
        const int nBranches = mLevels[l].end - mLevels[l].begin;
        if (nBranches == 0) break;

        const uint32_t maxThreads = std::min(nBranches, omp_get_max_threads());

        std::vector<std::array<uint32_t, 8> > atomSizes(nBranches);
        std::vector<std::array<uint32_t, 8> > atomOffsets(nBranches);
        std::vector<uint32_t> branchSizes(nBranches, 0);

        #pragma omp parallel for schedule(static) num_threads(maxThreads)
        for (int i = 0; i < nBranches; ++i) 
        {
            const uint32_t branchId  = mLevels[mDeepestLevel].begin + i;
            const uint32_t size      = mBranches[branchId].atomsSize;
            const uint32_t groupSize = (size + 127) / 128;
            const uint32_t begin     = mBranches[branchId].atomsOffset;
            const uint32_t end       = begin + size;
            
            mCompute->begin();
            mCompute->bind(*mFindPipeline);
            mCompute->push(&branchId, sizeof(uint32_t));
            mCompute->dispatch(groupSize);
            mCompute->submitAndWait();

            for (auto a = begin; a < end; ++a) 
            {
                const uint32_t o = mAtoms[mOrders[a]].parent >> OctantOffsetBitNumber;
                ++atomSizes[i][o];
            }

            uint32_t tmpOffset = begin;
            uint32_t isBranch  = 0;

            for (uint32_t o = 0; o < 8; ++o) 
            {
                atomOffsets[i][o]  = tmpOffset;
                tmpOffset         += atomSizes[i][o];

                if (atomSizes[i][o] > 1) 
                {
                    isBranch |= (1u << o);
                    ++branchSizes[branchId];
                }
            }

            mBranches[branchId].isBranchMask = isBranch;
        }

        std::vector<uint32_t> branchOffsets(nBranches, 0);
        uint32_t nextBranchOffset = mLevels[l].end;

        for (int i = 0; i < nBranches; ++i) 
        {
            branchOffsets[i]  = nextBranchOffset;
            nextBranchOffset += branchSizes[i];
        }

        mLevels[l+1].begin = mLevels[l].end;
        mLevels[l+1].end   = nextBranchOffset;

        const float factor          = 1.f / (1u << (l + 1));
        const float myLength        = baseLength * factor;
        const Math::vec3 myBox      = box * factor * 2.f;
        const Math::vec3 myBoxHalf  = box * factor;

        #pragma omp parallel for schedule(static) num_threads(maxThreads)
        for (int i = 0; i < nBranches; ++i) 
        {
            const uint32_t branchId = mLevels[mDeepestLevel].begin + i;
            const uint32_t isBranch = mBranches[branchId].isBranchMask;
            const Math::vec3 myCenter{mBranches[branchId].px, mBranches[branchId].px, mBranches[branchId].px};
            const Math::vec3 myBoxOff  = boxOffset + myBox * floor((myCenter - boxOffset) / myBox);

            mBranches[branchId].branchOffset = branchOffsets[i];

            for (uint32_t o = 0; o < 8; ++o) 
            {
                if(isBranch & (1u << o))
                {
                    const uint32_t   idx  = branchOffsets[i];
                    const Math::vec3 bOff = myBoxOff + Math::vec3
                    (
                        bool(o & 1u) ? myBoxHalf.x : 0.f,
                        bool(o & 2u) ? myBoxHalf.y : 0.f,
                        bool(o & 4u) ? myBoxHalf.z : 0.f
                    );

                    const Math::vec3 bCenter = bOff + myBoxHalf * 0.5f;

                    mBranches[idx].px = bCenter.x;
                    mBranches[idx].py = bCenter.y;
                    mBranches[idx].pz = bCenter.z;
                    mBranches[idx].mass = 0.f;
                    mBranches[idx].boxLength = myLength;
                    mBranches[idx].atomsOffset = atomOffsets[i][o];
                    mBranches[idx].atomsSize   = atomSizes[i][o];
                    mBranches[idx].branchOffset = nextBranchOffset;
                    mBranches[idx].isBranchMask = 0;
                    mBranches[idx].parent = branchId | (o << OctantOffsetBitNumber);

                    ++branchOffsets[i];

                    const uint32_t begin = atomOffsets[i][o];
                    const uint32_t end   = begin + atomSizes[i][o];
                    
                    for (uint32_t a = begin; a < end; ++a) mAtoms[mOrders[a]].parent = idx | (o << OctantOffsetBitNumber);
                }
            }

            const uint32_t begin = mBranches[branchId].atomsOffset;
            const uint32_t end   = begin + mBranches[branchId].atomsSize;
            std::vector<uint32_t> nextOrder(end - begin);

            for (uint32_t a = begin; a < end; ++a)
            {
                const uint32_t o  = mAtoms[mOrders[a]].parent >> OctantOffsetBitNumber;
                const uint32_t an = atomOffsets[i][o] - begin;
                nextOrder[an] = mOrders[a];
                
                ++atomOffsets[i][o];
            }
            std::copy(nextOrder.begin(), nextOrder.end(), &mOrders[begin]);
        }
    }

    

    
    //auto start = std::chrono::steady_clock::now();
    //auto end = std::chrono::steady_clock::now();
    //printf("findOct: %lfms\n", std::chrono::duration<double, std::milli>(end - start).count());


/*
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

    // init, find octant, counting, und wieder von vorn. Der counting-Pass
    // legt level[currentLevel + 1] an. Ist die naechste Ebene leer, ist der
    // Baum fertig.
    uint currentLevel = 0;
    for (; currentLevel < kMaxLevels; ++currentLevel)
    {
        readLevels();
        const auto begin = mHostLevels[currentLevel].begin;
        const auto end = mHostLevels[currentLevel].end;

        if(end == begin) break;

        mCompute->begin();
        //mCompute->computeBarrier();
        
        mCompute->bind(*mFindPipeline);
        mCompute->dispatch(atomGroups);

        mCompute->computeBarrier();

        mCompute->bind(*mCountPipeline);
        mCompute->dispatch(end - begin);

        mCompute->submitAndWait();
        //mCompute->computeBarrier();
    }
    mLevelCount = currentLevel;
*/
    return true;
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
