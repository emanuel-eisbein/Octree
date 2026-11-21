#pragma once

#include "Math/Math.h"

#include <vector>


namespace Graphics { //-------------------------------------------------------------------------------------------------

struct Scene;
class RenderObject;
//----------------------------------------------------------------------------------------------------------------------

} // namespace Graphics ------------------------------------------------------------------------------------------------

namespace Graphics { //-------------------------------------------------------------------------------------------------

struct Scene
{
    using Objects = std::vector<RenderObject*>;
    
    Objects     objects{};
    Math::mat4  view{Math::identity()};
    Math::mat4  perspektive{Math::identity()};

};

} // namespace Graphics ------------------------------------------------------------------------------------------------
