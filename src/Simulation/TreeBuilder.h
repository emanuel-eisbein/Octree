#pragma once

#include "Gpu/Buffer.h"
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
    using Buffer          = Gpu::Buffer;
    //------------------------------------------------------------------------------------------------------------------

    public:

        // Muss zu local_size_x in treeInit/treeFindOctant passen.
        static constexpr uint32_t kAtomLocalSize = 64;
        // treeCountChilds verarbeitet einen Branch mit acht Invocations.
        static constexpr uint32_t kBranchLocalSize = 8;
        //--------------------------------------------------------------------------------------------------------------

        TreeBuilder(const std::vector<Atom>& atoms, VulkanEngine* engine);
        ~TreeBuilder();
        //--------------------------------------------------------------------------------------------------------------

        TreeBuilder(const TreeBuilder&)             = delete;
        TreeBuilder(TreeBuilder&&)                  = delete;
        TreeBuilder& operator =(const TreeBuilder&) = delete;
        TreeBuilder& operator =(TreeBuilder&&)      = delete;
        //--------------------------------------------------------------------------------------------------------------

        bool isValid() const noexcept {return mIsValid;}

        // Die Box ist symmetrisch um den Ursprung. Ohne explizite Box wird
        // eine wuerfelfoermige Box berechnet, die alle Atome enthaelt.
        bool buildTree(const std::vector<Atom>& atoms);
        bool buildGpuTree(const std::vector<Atom>& atoms);
        bool buildGpuTree(const std::vector<Atom>& atoms, const Math::vec3& box);
        //--------------------------------------------------------------------------------------------------------------

        // Ergebnis des letzten erfolgreichen buildGpuTree(). levels()[0] ist
        // der Root; levelCount() ist die Anzahl belegter Ebenen.
        const std::vector<Level>& levels() const noexcept {return mHostLevels;}
        uint32_t levelCount() const noexcept {return mLevelCount;}
        uint32_t branchCount() const noexcept
        {
            return (mLevelCount == 0) ? 0 : mHostLevels[mLevelCount - 1].end;
        }
        //--------------------------------------------------------------------------------------------------------------

    private:

        bool createPipelines();
        bool createBuffers(const std::vector<Atom>& atoms);
        void releaseResources();
        //--------------------------------------------------------------------------------------------------------------

        bool bindDescriptors();
        bool uploadAtoms(const std::vector<Atom>& atoms);
        bool uploadControls(const Controls& controls);
        bool uploadLevels();
        bool readLevels();
        bool run(const ComputePipeline& pipeline, uint32_t groupCount);
        //--------------------------------------------------------------------------------------------------------------

        static Math::vec3 fitBoxToAtoms(const std::vector<Atom>& atoms);
        //--------------------------------------------------------------------------------------------------------------

        VulkanEngine* mEngine{nullptr};
        ComputeContext* mCompute{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        std::unique_ptr<ComputePipeline> mInitPipeline{};
        std::unique_ptr<ComputePipeline> mFindPipeline{};
        std::unique_ptr<ComputePipeline> mCountPipeline{};
        //--------------------------------------------------------------------------------------------------------------

        // Device-Buffer. mAtoms/mOrder werden im Konstruktor angelegt, die
        // uebrigen Buffer folgen in createBuffers().
        Buffer mAtoms{};
        Buffer mOrder{};
        Buffer mNextOrder{};
        Buffer mLevels{};
        Buffer mBranches{};
        Buffer mControls{};
        Buffer mCounters{};
        //--------------------------------------------------------------------------------------------------------------

        // Host-Staging fuer Upload und Readback.
        Buffer mAtomsUpload{};
        Buffer mLevelsUpload{};
        Buffer mLevelsReadback{};
        Buffer mControlsUpload{};
        //--------------------------------------------------------------------------------------------------------------

        uint32_t mNatoms{0};
        uint32_t mBranchCapacity{0};
        uint32_t mCounterCapacity{0};
        //--------------------------------------------------------------------------------------------------------------

        // Host-Kopie der Ebenen. Die Shader schreiben nur die GPU-Kopie; nach
        // jedem counting-Pass wird sie zurueckgelesen.
        std::vector<Level> mHostLevels{};
        uint32_t mLevelCount{0};
        //--------------------------------------------------------------------------------------------------------------

        bool mIsValid{false};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
