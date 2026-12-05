#pragma once

#include "Gpu/Buffer.h"
#include "Math/Math.h"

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

// Barnes-Hut-Kraft auf der GPU.
//
// Der Pass entspricht CpuSimulator::calculateAcceleration: Fuer jedes Atom
// wird beim tiefsten Branch gestartet, der es enthaelt, und der Baum
// aufsteigend traversiert. Ist das Oeffnungskriterium erfuellt, wird ein
// Kind-Branch als Schwerpunkt genommen, sonst weiter abgestiegen.
//
// Erwartete Eingaben:
//   - atoms    : Atome in Baumordnung (TreeBuilder::gpuAtoms()).
//                Atom.parent zeigt auf den tiefsten Branch + Oktanten.
//                Die Beschleunigung/Energie wird in dieselben Atome
//                zurueckgeschrieben (ax/ay/az, epot).
//   - branches : GpuBranch-Array (TreeBuilder::gpuBranches()).
//                octantMask trennt Branch- und Leaf-Oktanten; der Atom-Offset
//                eines Oktanten wird aus atomsOffset laufend aufsummiert.
//
// Wichtig: Der Baum-Builder fuellt px/py/pz mit dem geometrischen Zentrum
// und mass mit 0. Vor diesem Pass muss deshalb ein Schwerpunkt-Pass laufen,
// der px/py/pz = Schwerpunkt und mass = Gesamtmasse je Branch setzt.
class EnerGrad
{
    using VulkanEngine    = Gpu::VulkanEngine;
    using ComputeContext  = Gpu::ComputeContext;
    using ComputePipeline = Gpu::Pipeline::ComputePipeline;
    using PipelinePtr     = std::unique_ptr<ComputePipeline>;
    //------------------------------------------------------------------------------------------------------------------

    public:

        EnerGrad(VulkanEngine* engine);
        ~EnerGrad();
        //--------------------------------------------------------------------------------------------------------------

        EnerGrad(const EnerGrad&)             = delete;
        EnerGrad(EnerGrad&&)                  = delete;
        EnerGrad& operator =(const EnerGrad&) = delete;
        EnerGrad& operator =(EnerGrad&&)      = delete;
        //--------------------------------------------------------------------------------------------------------------

        // box ist die periodische Simulationsbox (Kantenlaengen), theta das
        // Barnes-Hut-Oeffnungskriterium. Die Atom- und Branch-Buffer muessen
        // device-lokal und beschreibbar bzw. lesbar sein.
        bool calculate
        (
            const Gpu::Buffer& atoms,
            uint32_t           atomCount,
            const Gpu::Buffer& branches,
            uint32_t           branchCount,
            const Math::vec3&  box,
            float              theta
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
