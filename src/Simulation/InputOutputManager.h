#pragma once

#include "Simulation/Parameter.h"
#include "Simulation/Structures.h"

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace Simulation { //-----------------------------------------------------------------------------------------------

// Kapselt das Datei-Input/Output der Simulation.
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
// Der Manager fasst keine Vulkan-Handles an. Den GPU->CPU-Readback erledigt
// der Simulator und uebergibt bereits vorliegende CpuAtoms. Dadurch laeuft der
// Worker-Thread ausschliesslich auf Host-Daten und braucht keine Sperre mit
// der Compute-Queue.
class InputOutputManager
{
    using CpuAtoms = std::vector<Atom>;
    //------------------------------------------------------------------------------------------------------------------

    public:

        explicit InputOutputManager(Parameter* parameter);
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
        mutable std::mutex      mMutex;
        std::condition_variable mWake;
        std::thread             mThread;
        std::unique_ptr<Snapshot> mPending;
        bool                    mStop{false};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
