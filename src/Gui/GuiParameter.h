#pragma once

#include "Simulation/Parameter.h"
#include "Math/Math.h"

namespace Gui {

struct LightParameter
{
    // 1. Licht- und Materialparameter
    Math::vec3 lightColor{Math::vec3{1.0f, 1.0f, 1.0f}};
    float ambientStrength  = 0.08f;
    Math::vec3 ambientColor{Math::vec3{1.0f, 1.0f, 1.0f}};
    float diffuseStrength  = 0.75f;
    Math::vec3 baseColor{Math::vec3{1.f, 0.f, 0.f}};
    float specularStrength = 0.7f;
    Math::vec3 lightDirection{Math::vec3{-0.5f, 0.8f, 1.0f}};
    float shininess        = 110.0f;  // hoch = kleiner, scharfer Glanzpunkt
    Math::vec3 cameraPosition{Math::vec3{0.0f, 0.0f, 4.0f}};
    float lightStrength    = 1.0f;
};
//----------------------------------------------------------------------------------------------------------------------

struct GuiParameter
{
    using SimulationParameter = Simulation::Parameter;
    //------------------------------------------------------------------------------------------------------------------

    SimulationParameter simulationParam{};
    LightParameter      lightParam{};
    float               spherScale{1.f};
    //------------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gui -----------------------------------------------------------------------------------------------------
