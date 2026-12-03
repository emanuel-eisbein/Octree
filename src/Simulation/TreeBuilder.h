#pragma once

#include "Gpu/GpuArray.hpp"
#include "Simulation/Structures.h"

#include <cstdint>
#include <memory>

namespace Gpu
{
    class VulkanEngine;
    class ComputeContext;
}

namespace Gpu::Pipeline
{
    class ComputePipeline;
}
//----------------------------------------------------------------------------------------------------------------------

namespace Simulation { //-----------------------------------------------------------------------------------------------

// Baut den BFS-Oktree mit den drei Compute-Passes auf der GPU:
//
//   treeInit.comp        -> Permutation, Root-Branch, Level 0
//   treeFindOctant.comp  -> Oktant jedes Atoms der aktuellen Ebene
//   treeCountChilds.comp -> Kinder zaehlen, Branch-Ranges anlegen, scatter
//
// find/count werden so lange wiederholt, bis die naechste Ebene keine
// Branches mehr enthaelt (level[current + 1].begin == level[current + 1].end).
//
// Die Atome bleiben an ihrem Index; nur order/nextOrder werden umsortiert.
// Ein Branch besitzt einen zusammenhaengenden Atom-Range [atomsOffset,
// atomsOffset + atomsSize).
class TreeBuilder
{
    using VulkanEngine    = Gpu::VulkanEngine;
    using ComputeContext  = Gpu::ComputeContext;
    using ComputePipeline = Gpu::Pipeline::ComputePipeline;
    using PipelinePtr     = std::unique_ptr<ComputePipeline>;
    //------------------------------------------------------------------------------------------------------------------

    using Atoms           = Gpu::GpuArray<Atom>;
    using Levels          = Gpu::GpuArray<Level>;
    using Orders          = Gpu::GpuArray<uint32_t>;
    using Branches        = Gpu::GpuArray<GpuBranch>;
    //------------------------------------------------------------------------------------------------------------------

    public:

        TreeBuilder(VulkanEngine* engine);
        ~TreeBuilder();
        //--------------------------------------------------------------------------------------------------------------

        TreeBuilder(const TreeBuilder&)             = delete;
        TreeBuilder(TreeBuilder&&)                  = delete;
        TreeBuilder& operator =(const TreeBuilder&) = delete;
        TreeBuilder& operator =(TreeBuilder&&)      = delete;
        //--------------------------------------------------------------------------------------------------------------


        // Die Box ist symmetrisch um den Ursprung. Ohne explizite Box wird
        // eine wuerfelfoermige Box berechnet, die alle Atome enthaelt.
        //bool buildTree(const std::vector<Atom>& atoms);
        bool buildTree(const std::vector<Atom>& atoms, const Math::vec3& box);
        //--------------------------------------------------------------------------------------------------------------

    private:

        void createPipelines();
        //--------------------------------------------------------------------------------------------------------------

        VulkanEngine*   mEngine{nullptr};
        ComputeContext* mCompute{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        PipelinePtr mFindPipeline{};
        //--------------------------------------------------------------------------------------------------------------

        Atoms    mAtoms;
        Levels   mLevels;
        Orders   mOrders;
        Branches mBranches;
        uint32_t mDeepestLevel{0};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
