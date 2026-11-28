#pragma once

#include "Math/Math.h"
#include <atomic>


namespace Simulation { //-----------------------------------------------------------------------------------------------

struct Parameter
{
    std::atomic<bool>       isRunning{false};
    std::atomic<bool>       isInitzialsed{false};
    std::atomic<unsigned>   nAtoms{100000};
    std::atomic<float>      freelength{2};
    std::atomic<Math::vec3> box{{1.f, 1.f, 1.f}};
    std::atomic<float>      theta{0.8};
    std::atomic<float>      dt{1e-3};
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
