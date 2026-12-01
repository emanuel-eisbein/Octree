#pragma once

#include "Gpu/Buffer.h"
#include "Math/Math.h"

#include <cstdint>
#include <memory>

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

// Push-Constant-Block von atoms2Octant.comp.
//
// Bewusst drei einzelne floats statt Math::vec3: Im Push-Constant-Block gilt
// std430, ein vec3 waere dort 16 Byte gross. Math::vec3 (glm) ist 12 Byte
// dicht; mit drei floats passen C++-Struct und Shader exakt zusammen.
struct Atom2OctantPush
{
    float    centerX;
    float    centerY;
    float    centerZ;
    uint32_t atomCount;
    uint32_t rootId;
};
static_assert(sizeof(Atom2OctantPush) == 20, "Atom2OctantPush must match atoms2Octant.comp");
//----------------------------------------------------------------------------------------------------------------------

// Ein Compute-Pass: ordnet jedes Atom dem Oktanten bezueglich eines
// Mittelpunkts zu und schreibt das Ergebnis nach Atom::parent.
//
// Die Klasse kapselt alles, was fuer den Pass noetig ist:
//   - Pipeline samt Descriptor-Set (einmalig im Konstruktor)
//   - Binden des Atom-Buffers
//   - Push-Constants und Dispatch
//
// Der Atom-Buffer muss mit VK_BUFFER_USAGE_STORAGE_BUFFER_BIT angelegt sein
// (so wie Initializer::createAtomsBuffer() es tut). Der Pass laeuft auf der
// Compute-Queue der VulkanEngine und wartet per Fence, bevor run()
// zurueckkehrt; danach sind die Ergebnisse fuer den Host bzw. den naechsten
// Submit sichtbar.
//
// Lebensdauer: Der Pass muss vor der VulkanEngine zerstoert werden (die
// Pipeline haengt an der PipelineFactory). Als Mitglied eines Simulators ist
// das automatisch der Fall, weil MainApp den Simulator vor der Engine
// freigibt.
class Atom2OctantPass
{
    using VulkanEngine    = Gpu::VulkanEngine;
    using ComputePipeline = Gpu::Pipeline::ComputePipeline;
    using PipelinePtr     = std::unique_ptr<ComputePipeline>;
    //------------------------------------------------------------------------------------------------------------------

    public:

        // Muss zur local_size_x-Deklaration in atoms2Octant.comp passen.
        static constexpr uint32_t kLocalSize = 64;
        //--------------------------------------------------------------------------------------------------------------

        explicit Atom2OctantPass(VulkanEngine* engine) noexcept;
        ~Atom2OctantPass();
        //--------------------------------------------------------------------------------------------------------------

        Atom2OctantPass(const Atom2OctantPass&)             = delete;
        Atom2OctantPass(Atom2OctantPass&&)                  = delete;
        Atom2OctantPass& operator =(const Atom2OctantPass&) = delete;
        Atom2OctantPass& operator =(Atom2OctantPass&&)      = delete;
        //--------------------------------------------------------------------------------------------------------------

        // true, wenn die Pipeline erfolgreich gebaut wurde.
        bool isValid() const noexcept {return mPipeline != nullptr;}
        //--------------------------------------------------------------------------------------------------------------

        // Fuehrt den Pass aus.
        //
        //   atoms     Storage-Buffer mit Atom-Eintraegen
        //   atomCount Anzahl der Atome im Buffer
        //   center    Mittelpunkt des Knotens (boxMittelpunkt)
        //
        // Rueckgabe false bei ungueltigen Handles oder einem Vulkan-Fehler.
        bool run(const Gpu::Buffer& atoms, uint32_t atomCount, uint32_t rootId, const Math::vec3& center);
        //--------------------------------------------------------------------------------------------------------------

    private:

        VulkanEngine* mEngine{nullptr};
        PipelinePtr   mPipeline{nullptr};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
