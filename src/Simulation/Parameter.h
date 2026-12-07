#pragma once

#include "Math/Math.h"

#include <atomic>
#include <cstdint>
#include <string>


namespace Simulation { //-----------------------------------------------------------------------------------------------

struct Parameter
{
    std::atomic<bool>       isRunning{false};
    std::atomic<bool>       isInitzialsed{false};
    std::atomic<bool>       isOutPutReady{false};
    std::atomic<unsigned>   nAtoms{100096};
    std::atomic<float>      freelength{100};
    std::atomic<Math::vec3> box{{1.f, 1.f, 1.f}};
    std::atomic<float>      angularMomentum{0.028f};
    std::atomic<float>      theta{1.f};

    // Zeitschrittweite. dt ist der Start-/Basiswert; ist adaptiveDt gesetzt,
    // passt der Simulator die tatsaechliche Schrittweite an die maximale
    // Beschleunigung und die Zahl der Korrektor-Iterationen an.
    // currentDt ist der zuletzt tatsaechlich benutzte Wert.
    std::atomic<float>      dt{5e-4};
    std::atomic<bool>       adaptiveDt{true};
    std::atomic<float>      dtMin{1e-6f};
    std::atomic<float>      dtMax{1e-1f};
    std::atomic<float>      currentDt{5e-4f};

    // Erlaubte Verschiebung durch Beschleunigung pro Schritt (reduzierte
    // Einheiten). Kleiner = konservativer. Wirkt als Obergrenze fuer dt.
    std::atomic<float>      dtAccelerationTolerance{1e-1f};

    // Datei-Input/Output. inputFileName leer = die Startkonfiguration wird
    // prozedural erzeugt (rotierende Scheibe). Die Beispieldatei default.xyz
    // im Build-Ordner wird nur ueber File > Open geladen.
    std::string             inputFileName{};
    std::string             outputDir{"~/"};

    // outputEnabled=false schreibt nichts auf die Platte (Default);
    // outputFrequency ist dann der Abstand zwischen zwei Snapshots.
    std::atomic<bool>       outputEnabled{false};
    std::atomic<uint32_t>   outputFrequency{100};
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
