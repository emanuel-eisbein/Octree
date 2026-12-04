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
// Am Ende des Builds sortiert treeSortAtoms.comp die Atome in Baumordnung.
// Die Ergebnis-Buffer (Atome, Branches, Level) bleiben device-lokal und
// koennen direkt von weiteren Compute-Passes (z. B. EnerGrad) gelesen werden.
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

        // Wie oben, aber die Atome liegen bereits als Device-Buffer vor. Der
        // Builder kopiert sie innerhalb seines Command-Buffers in seinen
        // internen Arbeitsbuffer; der Aufrufer-Buffer bleibt unveraendert.
        bool buildTree(const Gpu::Buffer& atoms, uint32_t atomCount, const Math::vec3& box);
        //--------------------------------------------------------------------------------------------------------------

        // Ergebnisse des letzten buildTree()-Aufrufs. Die Referenzen bleiben
        // gueltig, bis der Builder zerstoert oder erneut gebaut wird.
        [[nodiscard]] const Gpu::Buffer& gpuAtoms()    const noexcept {return mSortedAtoms.bufferRef();}
        [[nodiscard]] const Gpu::Buffer& gpuBranches() const noexcept {return mBranches.bufferRef();}
        [[nodiscard]] const Gpu::Buffer& gpuLevels()   const noexcept {return mLevels.bufferRef();}
        [[nodiscard]] uint32_t           atomCount()   const noexcept {return mAtomCount;}
        [[nodiscard]] uint32_t           branchCount() const noexcept {return mBranchCount;}
        [[nodiscard]] uint32_t           levelCount()  const noexcept {return mLevelCount;}
        //--------------------------------------------------------------------------------------------------------------

    private:

        void createPipelines();
        //--------------------------------------------------------------------------------------------------------------

        bool buildTreeImpl
        (
            uint32_t             atomCount,
            const Math::vec3&    box,
            const std::vector<Atom>* hostAtoms,
            const Gpu::Buffer*   deviceAtoms
        );
        //--------------------------------------------------------------------------------------------------------------

        VulkanEngine*   mEngine{nullptr};
        ComputeContext* mCompute{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        PipelinePtr mLevelPipeline{};
        PipelinePtr mPreparePipeline{};
        PipelinePtr mSortPipeline{};
        //--------------------------------------------------------------------------------------------------------------

        Atoms    mAtoms;          // Arbeitskopie waehrend des Builds
        Atoms    mSortedAtoms;    // Atome in Baumordnung (Ergebnis)
        Levels   mLevels;
        Orders   mOrders;
        Orders   mSortPos;
        Orders   mDispatchArgs;
        Orders   mBranchAlloc;
        Branches mBranches;
        uint32_t mAtomCount{0};
        uint32_t mBranchCount{0};
        uint32_t mLevelCount{0};
        uint32_t mDeepestLevel{0};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
