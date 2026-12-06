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
//   - atoms    : Atome in Baumordnung (Simulator-Atom-Buffer).
//   - branches : GpuBranch-Array (Simulator-Branch-Buffer).
//                octantMask trennt Branch- und Leaf-Oktanten; Leaf-Offsets
//                werden aus atomsOffset laufend aufsummiert,
//                branchOffset + popcount(...) liefert den Kind-Branch.
//   - levels   : Level-Array (TreeBuilder::gpuLevels()).
//
// Ergebnis: Branch.px/py/pz = Schwerpunkt, Branch.mass = Gesamtmasse.
// Ein anschliessender Kraft-Pass (EnerGrad) kann damit direkt arbeiten.
//
// Zusaetzlich liegen hier die beiden Reduktions-Pipelines des Schritts:
//   - maxError()        : groesster Korrektor-Fehler pro Atom -> ein float
//   - maxAcceleration() : groesste Beschleunigungsmagnitude   -> ein float
// Beide lesen einen Eingabe-Buffer und schreiben in einen kleinen,
// host-sichtbaren Ergebnis-Buffer, der dem Averager gehoert.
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
        bool calculateCenterOfMass
        (
            const Gpu::Buffer& atoms,
            const Gpu::Buffer& branches,
            uint32_t           branchCount,
            const Gpu::Buffer& levels,
            uint32_t           levelCount
        );
        //--------------------------------------------------------------------------------------------------------------

        // Maximaler Fehler eines Korrektor-Durchlaufs. errors enthaelt ein
        // float pro Atom (zweiter Integrator). Rueckgabe 0 bei Fehlern.
        float maxError(const Gpu::Buffer& errors, uint32_t atomCount);
        //--------------------------------------------------------------------------------------------------------------

        // Maximale Beschleunigungsmagnitude der Atome (ax/ay/az). Dient der
        // adaptiven Zeitschrittweite als Sicherheitsgrenze.
        float maxAcceleration(const Gpu::Buffer& atoms, uint32_t atomCount);
        //--------------------------------------------------------------------------------------------------------------

    private:

        void createBuffers();
        void createPipelines();
        //--------------------------------------------------------------------------------------------------------------

        VulkanEngine*   mEngine{nullptr};
        ComputeContext* mCompute{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        PipelinePtr mPipeline{};
        PipelinePtr mReduceMaxErrorPipeline{};
        PipelinePtr mReduceMaxAccelerationPipeline{};
        //--------------------------------------------------------------------------------------------------------------

        // Kleine, host-sichtbare Ergebnis-Buffer der Reduktionen.
        Gpu::Buffer mMaxError{};
        Gpu::Buffer mMaxAcceleration{};
        //--------------------------------------------------------------------------------------------------------------
};

//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
