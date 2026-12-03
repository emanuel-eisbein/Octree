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

// Baut den BFS-Oktree vollstaendig auf der GPU:
//
//   treeBuildLevel.comp  -> pro Ebene: Oktanten bestimmen, zaehlen,
//                           Kind-Branches anlegen und scatter
//
// Pro Ebene wird genau ein indirekter Dispatch abgesetzt; eine Workgroup
// bearbeitet einen Branch. Die Branch-Ids der naechsten Ebene werden auf der
// GPU per atomarem Allokator vergeben. Ein kleiner Prepare-Pass schreibt die
// Workgroup-Anzahl fuer die naechste Ebene, sodass alle Ebenen in einem
// einzigen Command-Buffer laufen. Der Host wartet nur einmal auf das Fence.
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

        PipelinePtr mLevelPipeline{};
        PipelinePtr mPreparePipeline{};
        //--------------------------------------------------------------------------------------------------------------

        Atoms    mAtoms;
        Levels   mLevels;
        Orders   mOrders;
        Orders   mDispatchArgs;
        Orders   mBranchAlloc;
        Branches mBranches;
        uint32_t mDeepestLevel{0};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
