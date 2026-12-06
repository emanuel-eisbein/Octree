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
    Math::vec3 midColor1{Math::vec3{0.f, 1.f, 0.f}};
    float specularStrength = 0.7f;
    Math::vec3 lightDirection{Math::vec3{-0.5f, 0.8f, 1.0f}};
    float shininess        = 110.0f;  // hoch = kleiner, scharfer Glanzpunkt
    Math::vec3 cameraPosition{Math::vec3{0.0f, 0.0f, 4.0f}};
    float lightStrength    = 1.0f;
    float midColor2R{1.f}, midColor2G{1.f}, midColor2B{0.f};
    float lowColorR{0.f}, lowColorG{0.f}, lowColorB{1.f};
    float heightColorR{1.f}, heightColorG{0.f}, heightColorB{0.f};
    float maxValue{3.5e2f};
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
