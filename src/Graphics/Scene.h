#pragma once

#include "Graphics/RenderObject.h"
#include "Math/Math.h"
#include "Gpu/Pipeline/RenderPipeline.h"

#include <memory>
#include <vector>

namespace Graphics { //-------------------------------------------------------------------------------------------------

struct Scene
{
    using Objects     = std::vector<std::unique_ptr<RenderObject> >;
    using Pipeline    = Gpu::Pipeline::RenderPipeline;
    using PipelinePtr = std::unique_ptr<Pipeline>;
    //------------------------------------------------------------------------------------------------------------------
    
    Objects     objects{};
    Math::mat4  perspectivView{Math::identity()};
    PipelinePtr pipeline{nullptr};
    //------------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu::Graphics -------------------------------------------------------------------------------------------   