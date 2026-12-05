#pragma once

#include "Gpu/GpuArray.hpp"
#include "Simulation/Structures.h"

#include <cstdint>
#include <memory>
#include <vector>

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
//
// Der Builder besitzt nur noch Scratch-Buffer (Level, Order, Sortier-
// Positionen). Atom- und Branch-Buffer gehoeren dem Simulator und werden pro
// Build uebergeben: gelesen wird atomsIn (dort wird auch Atom.parent
// geschrieben), die Baumordnung landet in atomsOut, die Branch-Records direkt
// in branches. Dadurch entfaellt das Kopieren dieser Buffer pro Schritt.
//
// Nur der erste Build kommt aus Host-Daten. Dafuer legt der Builder einen
// kurzlebigen, gemappten Staging-Buffer an, der nach dem Build wieder frei
// ist; danach arbeiten alle Builds direkt auf den Simulator-Buffern.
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


        // Erster Build aus Host-Atomen. Die Atome werden einmal in einen
        // gemappten Staging-Buffer kopiert und von dort sortiert. atomsOut und
        // branches muessen device-seitig beschreibbar sein; branches zusaetzlich
        // host-sichtbar, weil der Root vom Host initialisiert wird.
        bool buildTree
        (
            const std::vector<Atom>& atoms,
            const Gpu::Buffer&       atomsOut,
            const Gpu::Buffer&       branches,
            const Math::vec3&        box
        );
        //--------------------------------------------------------------------------------------------------------------

        // Folge-Builds direkt aus dem Simulator-Zustand. atomsIn wird gelesen
        // (und bekommt Atom.parent geschrieben), atomsOut nimmt die
        // Baumordnung auf, branches die Branch-Records.
        bool buildTree
        (
            const Gpu::Buffer& atomsIn,
            const Gpu::Buffer& atomsOut,
            const Gpu::Buffer& branches,
            uint32_t           atomCount,
            const Math::vec3&  box
        );
        //--------------------------------------------------------------------------------------------------------------

        // Ergebnisse des letzten buildTree()-Aufrufs. gpuLevels() bleibt
        // gueltig, bis der Builder zerstoert oder erneut gebaut wird.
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
            uint32_t           atomCount,
            const Math::vec3&  box,
            const Gpu::Buffer& atomsIn,
            const Gpu::Buffer& atomsOut,
            const Gpu::Buffer& branches
        );
        //--------------------------------------------------------------------------------------------------------------

        VulkanEngine*   mEngine{nullptr};
        ComputeContext* mCompute{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        PipelinePtr mLevelPipeline{};
        PipelinePtr mPreparePipeline{};
        PipelinePtr mSortPipeline{};
        //--------------------------------------------------------------------------------------------------------------

        Levels   mLevels;
        Orders   mOrders;
        Orders   mSortPos;
        Orders   mDispatchArgs;
        Orders   mBranchAlloc;
        uint32_t mAtomCount{0};
        uint32_t mBranchCount{0};
        uint32_t mLevelCount{0};
        uint32_t mDeepestLevel{0};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
