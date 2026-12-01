#pragma once

#include "Gpu/Buffer.h"
#include "Simulation/Structures.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace Gpu
{
    class VulkanEngine;
}

namespace Gpu::Pipeline
{
    class ComputePipeline;
}
//----------------------------------------------------------------------------------------------------------------------

namespace Simulation { //-----------------------------------------------------------------------------------------------

// Baut den BFS-Oktree komplett auf der GPU.
//
// Ein Workgroup pro Branch der aktuellen Ebene. Die Atom-Ranges sind
// zusammenhaengend (Invariante aus dem Scatter der vorherigen Ebene), deshalb
// braucht der Host weder Ranges noch Oktanten zu kennen: Er dispatcht pro
// Ebene genau so viele Workgroups, wie die Frontier Knoten hat.
//
// Was der Builder erzeugt:
//   - branches  : Branch-Array, Index 0 ist der Root
//   - order     : Permutation der Atomindizes, levelweise umsortiert
//   - levels    : Branch-Range [begin, end) je Ebene (Host-Kopie)
//   - Atom::parent im uebergebenen Atom-Buffer (Oktant + Branch gepackt)
//
// Die Atome selbst werden nicht permutiert; es wird nur order getauscht.
//
// Lebensdauer: Der Builder muss vor der VulkanEngine zerstoert werden. Als
// Mitglied eines Simulators ist das automatisch der Fall.
class OctreeBuilder
{
    using VulkanEngine    = Gpu::VulkanEngine;
    using ComputePipeline = Gpu::Pipeline::ComputePipeline;
    //------------------------------------------------------------------------------------------------------------------

    public:

        // Muss zu local_size_x in octreeInit.comp/octreeLevel.comp passen.
        static constexpr uint32_t kLocalSize = 64;
        //--------------------------------------------------------------------------------------------------------------

        explicit OctreeBuilder(VulkanEngine* engine) noexcept;
        ~OctreeBuilder();
        //--------------------------------------------------------------------------------------------------------------

        OctreeBuilder(const OctreeBuilder&)             = delete;
        OctreeBuilder(OctreeBuilder&&)                  = delete;
        OctreeBuilder& operator =(const OctreeBuilder&) = delete;
        OctreeBuilder& operator =(OctreeBuilder&&)      = delete;
        //--------------------------------------------------------------------------------------------------------------

        bool isValid() const noexcept
        {
            return mInitPipeline != nullptr && mLevelPipeline != nullptr;
        }
        //--------------------------------------------------------------------------------------------------------------

        // Baut den Baum neu. Die Buffer werden wiederverwendet, solange sich
        // atomCount nicht aendert.
        //
        //   atoms     Storage-Buffer mit atomCount Eintraegen. Geschrieben wird
        //             nur Atom::parent.
        //   atomCount Anzahl der Atome.
        //   box       Kantenlaengen der Simulationsbox. Der Baum liegt
        //             symmetrisch um den Ursprung (rootMin = -box/2).
        //
        // Rueckgabe false bei ungueltigen Handles, Vulkan-Fehlern oder wenn
        // das Tiefenlimit kMaxLevels erreicht wird, bevor der Baum fertig ist.
        bool build(const Gpu::Buffer& atoms, uint32_t atomCount, const Math::vec3& box);
        //--------------------------------------------------------------------------------------------------------------

        // Branch-Array. Gueltig bis zum naechsten build() oder zur Zerstoerung.
        const Gpu::Buffer& branches() const noexcept {return mBranches;}

        // Permutation nach dem letzten build(): order[i] ist der Atomindex an
        // Position i. Zeigt auf den Ping-Pong-Buffer mit dem letzten Stand.
        const Gpu::Buffer& order() const noexcept {return *mOrderCurrent;}

        // Branch-Range je Ebene. levels()[0] ist der Root, danach eine Ebene
        // pro Tiefe. end - begin ist die Anzahl der Branches dieser Ebene.
        const std::vector<Level>& levels() const noexcept {return mLevels;}

        // Anzahl der belegten Branches (inklusive Root).
        uint32_t branchCount() const noexcept {return mBranchCount;}

        // Anzahl der Atome des letzten build().
        uint32_t atomCount() const noexcept {return mCapacity;}
        //--------------------------------------------------------------------------------------------------------------

    private:

        bool ensureBuffers(uint32_t atomCount);
        void releaseBuffers();
        bool readCounters(Counters& counters);
        //--------------------------------------------------------------------------------------------------------------

        VulkanEngine* mEngine{nullptr};
        std::unique_ptr<ComputePipeline> mInitPipeline{};
        std::unique_ptr<ComputePipeline> mLevelPipeline{};
        //--------------------------------------------------------------------------------------------------------------

        Gpu::Buffer mOrder[2]{};
        Gpu::Buffer mFrontier[2]{};
        Gpu::Buffer mBranches{};
        Gpu::Buffer mCounters{};
        Gpu::Buffer mCountersHost{};
        //--------------------------------------------------------------------------------------------------------------

        uint32_t           mCapacity{0};
        uint32_t           mBranchCount{0};
        std::vector<Level> mLevels{};
        Gpu::Buffer*       mOrderCurrent{&mOrder[0]};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
