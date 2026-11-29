#pragma once

#include "Math/Math.h"
#include <atomic>


namespace Simulation { //-----------------------------------------------------------------------------------------------

struct Parameter
{
    std::atomic<bool>       isRunning{false};
    std::atomic<bool>       isInitzialsed{false};
    std::atomic<bool>       isOutPutReady{false};
    std::atomic<unsigned>   nAtoms{10000};
    std::atomic<float>      freelength{10};
    std::atomic<Math::vec3> box{{1.f, 1.f, 1.f}};
    std::atomic<float>      theta{0.8f};
    std::atomic<float>      dt{1e-3};
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
