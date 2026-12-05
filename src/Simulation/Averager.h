#pragma once

#include "Gpu/Buffer.h"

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

// Schwerpunkt und Gesamtmasse je Branch auf der GPU.
//
// Entspricht CpuSimulator::calculateCenterOfMass, arbeitet aber einen Branch
// pro Thread und traversiert die Ebenen von unten nach oben. Kinder werden im
// Baum-Builder immer nach ihren Parents angelegt und liegen damit in
// spaeteren Ebenen; nach dem Pass einer Ebene sind alle Kind-Werte fertig.
//
// Erwartete Eingaben:
//   - atoms    : Atome in Baumordnung (TreeBuilder::gpuAtoms()).
//   - branches : GpuBranch-Array (TreeBuilder::gpuBranches()).
//                octantMask trennt Branch- und Leaf-Oktanten; Leaf-Offsets
//                werden aus atomsOffset laufend aufsummiert,
//                branchOffset + popcount(...) liefert den Kind-Branch.
//   - levels   : Level-Array (TreeBuilder::gpuLevels()).
//
// Ergebnis: Branch.px/py/pz = Schwerpunkt, Branch.mass = Gesamtmasse.
// Ein anschliessender Kraft-Pass (EnerGrad) kann damit direkt arbeiten.
class Averager
{
    using VulkanEngine    = Gpu::VulkanEngine;
    using ComputeContext  = Gpu::ComputeContext;
    using ComputePipeline = Gpu::Pipeline::ComputePipeline;
    using PipelinePtr     = std::unique_ptr<ComputePipeline>;
    //------------------------------------------------------------------------------------------------------------------

    public:

        Averager(VulkanEngine* engine);
        ~Averager();
        //--------------------------------------------------------------------------------------------------------------

        Averager(const Averager&)             = delete;
        Averager(Averager&&)                  = delete;
        Averager& operator =(const Averager&) = delete;
        Averager& operator =(Averager&&)      = delete;
        //--------------------------------------------------------------------------------------------------------------

        // levelCount ist die Anzahl nicht-leerer Ebenen
        // (TreeBuilder::levelCount()). branchCount dient nur der Validierung.
        bool calculate
        (
            const Gpu::Buffer& atoms,
            const Gpu::Buffer& branches,
            uint32_t           branchCount,
            const Gpu::Buffer& levels,
            uint32_t           levelCount
        );
        //--------------------------------------------------------------------------------------------------------------

    private:

        void createPipelines();
        //--------------------------------------------------------------------------------------------------------------

        VulkanEngine*   mEngine{nullptr};
        ComputeContext* mCompute{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        PipelinePtr mPipeline{};
        //--------------------------------------------------------------------------------------------------------------
};

//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
