#pragma once

#include "Graphics/RenderObject.h"
#include "Math/Math.h"
#include "Gpu/Pipeline/RenderPipeline.h"
#include "Gui/GuiParameter.h"

#include <memory>
#include <vector>

namespace Graphics { //-------------------------------------------------------------------------------------------------

struct Scene
{
    using Objects     = std::vector<std::unique_ptr<RenderObject> >;
    using Pipeline    = Gpu::Pipeline::RenderPipeline;
    using PipelinePtr = std::unique_ptr<Pipeline>;
    using Light       = Gui::LightParameter;
    //------------------------------------------------------------------------------------------------------------------
    
    Objects     objects{};
    Math::mat4  perspectivView{Math::identity()};
    PipelinePtr pipeline{nullptr};
    Light*      light{nullptr};    
    //------------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu::Graphics -------------------------------------------------------------------------------------------   