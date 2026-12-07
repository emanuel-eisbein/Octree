#pragma once

#include "Simulation/Parameter.h"
#include "Simulation/Structures.h"

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace Gpu
{
    class VulkanEngine;
    class ComputeContext;
    struct Buffer;
}

namespace Gpu::Pipeline
{
    class ComputePipeline;
}

namespace Simulation { //-----------------------------------------------------------------------------------------------

// Kapselt Datei-Input/Output und die GPU-seitigen Veroeffentlichungsschritte
// der Simulation.
//
// Schreiben laeuft auf einem eigenen Worker-Thread: Der Simulator uebergibt
// einen Snapshot (Atomzustand + Box), der Manager schreibt ihn, waehrend die
// Simulation schon weiterrechnet. Ist der Worker noch mit dem vorherigen
// Snapshot beschaeftigt, wird der neue verworfen. So entsteht kein Rueckstau
// und der Simulator-Thread blockiert nie auf der Festplatte.
//
// Lesen ist synchron: Die Startkonfiguration wird genau einmal vor dem ersten
// Schritt benoetigt; ein Thread wuerde dort nur zusaetzliche Synchronisation
// kosten.
//
// Zusaetzlich erzeugt der Manager die zufaellige Startverteilung und
// veroeffentlicht den Atomzustand ueber updateInstances() im Instanz-Buffer
// der Scene. Diese beiden Aufgaben laufen auf dem Simulator-Thread und
// benutzen dessen Compute-Queue; der Schreib-Worker arbeitet weiterhin
// ausschliesslich auf Host-Daten.
class InputOutputManager
{
    using CpuAtoms    = std::vector<Atom>;
    using Buffer      = Gpu::Buffer;
    using PipelinePtr = std::unique_ptr<Gpu::Pipeline::ComputePipeline>;
    //------------------------------------------------------------------------------------------------------------------

    public:

        InputOutputManager(Parameter* parameter, Gpu::VulkanEngine* engine);
        ~InputOutputManager();
        //--------------------------------------------------------------------------------------------------------------

        InputOutputManager(const InputOutputManager&)             = delete;
        InputOutputManager(InputOutputManager&&)                  = delete;
        InputOutputManager& operator =(const InputOutputManager&) = delete;
        InputOutputManager& operator =(InputOutputManager&&)      = delete;
        //--------------------------------------------------------------------------------------------------------------

        // Startet bzw. stoppt den Schreib-Thread. stop() schreibt einen noch
        // anstehenden Snapshot fertig und wartet danach auf den Thread.
        void start();
        void stop();
        //--------------------------------------------------------------------------------------------------------------

        // Liest Parameter::inputFileName in atoms und die Box aus der
        // Dateikopfzeile. Gibt false zurueck, wenn kein Dateiname gesetzt ist
        // oder die Datei nicht gelesen werden kann; atoms bleibt dann
        // unveraendert.
        bool readAtoms(CpuAtoms& atoms, Math::vec3& box);
        //--------------------------------------------------------------------------------------------------------------

        // Liest eine explizit angegebene xyz-Datei (Open-Menue). Format wie
        // die Ausgabe: Atomzahl, "Box: bx by bz", danach pro Atom
        // "Xx px py pz vx vy vz". atoms bleibt bei einem Fehler unveraendert.
        bool readAtoms(const std::string& path, CpuAtoms& atoms, Math::vec3& box);
        //--------------------------------------------------------------------------------------------------------------

        // Schreibt einen Atomzustand im selben Format wie die Snapshots
        // (Save-Menue). Erzeugt fehlende Verzeichnisse.
        bool saveAtoms(const std::string& path, const CpuAtoms& atoms, const Math::vec3& box) const;
        //--------------------------------------------------------------------------------------------------------------

        // Erzeugt eine zufaellige Startverteilung in atoms und legt die daraus
        // resultierende Box in Parameter::box ab. Wird nur benutzt, wenn keine
        // Eingabedatei geladen wurde.
        void genNormalDistribution(CpuAtoms& atoms);
        //--------------------------------------------------------------------------------------------------------------

        // Kopiert den aktuellen Atomzustand in den Instanz-Buffer der Scene.
        // Parameter::isOutPutReady verhindert, dass derselbe Zustand mehrfach
        // veroeffentlicht wird. Gibt true zurueck, wenn der Zustand
        // veroeffentlicht ist.
        bool updateInstances
        (
            const Buffer&     atoms,
            Buffer&           instances,
            uint32_t          atomCount,
            const Math::vec3& box
        );
        //--------------------------------------------------------------------------------------------------------------

        // Uebergibt einen Snapshot an den Schreib-Thread (move, kein Copy).
        // Gibt false zurueck, wenn kein Thread laeuft oder bereits ein
        // Snapshot wartet.
        bool writeSnapshot(uint32_t step, CpuAtoms&& atoms, const Math::vec3& box);
        //--------------------------------------------------------------------------------------------------------------

        // true, wenn der Schreib-Thread einen neuen Snapshot annehmen kann.
        // Waehrend eines laufenden Schreibvorgangs kann dennoch genau ein
        // weiterer Snapshot in der Warteschlange stehen.
        bool idle() const;
        //--------------------------------------------------------------------------------------------------------------

    private:

        struct Snapshot
        {
            uint32_t  step{0};
            CpuAtoms  atoms{};
            Math::vec3 box{};
        };
        //--------------------------------------------------------------------------------------------------------------

        void run();
        bool writeFile(const Snapshot& snapshot) const;
        std::string stepPath(uint32_t step) const;
        //--------------------------------------------------------------------------------------------------------------

        Parameter*              mParameter{nullptr};
        Gpu::ComputeContext*    mCompute{nullptr};
        PipelinePtr             mUpdateInstancesPipeline{};
        std::mt19937            mRandom;
        //--------------------------------------------------------------------------------------------------------------
        mutable std::mutex      mMutex;
        std::condition_variable mWake;
        std::thread             mThread;
        std::unique_ptr<Snapshot> mPending;
        bool                    mStop{false};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
