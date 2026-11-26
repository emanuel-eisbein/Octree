#pragma once

#include "Math/Math.h"
#include <cstdint>
#include <glm/fwd.hpp>

namespace Simulation { //-----------------------------------------------------------------------------------------------

struct Atom
{
    Math::vec3 pos{};
    Math::vec3 vel{};
    Math::vec3 acc{};
    unsigned parent{0};
};
//----------------------------------------------------------------------------------------------------------------------

struct Branch
{
    Math::vec3 BoxOffset{1.0};
    uint32_t   atomsOffset{0};
    uint32_t   atomsSize[8]{};
    uint32_t   branchesOffset{0};
    uint32_t   branchSize[8]{};
    unsigned parent{0};
};
//----------------------------------------------------------------------------------------------------------------------

struct Output
{
    Math::vec3 pos{};
    Math::vec3 vel{};
    Math::vec3 acc{};
};
//----------------------------------------------------------------------------------------------------------------------

// Die GPU-Shader (publish.comp) und Graphics::RenderInstanceVertex benutzen
// dasselbe Speicherlayout. glm::vec3 ist ohne GLM_FORCE_DEFAULT_ALIGNED_GENTYPES
// dicht gepackt (drei Floats), deshalb sind die Groessen fest.
static_assert(sizeof(Atom)   == 40, "Simulation::Atom must match publish.comp (std430, 40 bytes)");
static_assert(sizeof(Branch) == 88, "Simulation::Branch must match octreeLevel.comp (std430, 88 bytes)");
static_assert(sizeof(Output) == 36, "Simulation::Output must match RenderInstanceVertex (36 bytes)");
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
   