#pragma once

#include "Graphics/RenderObject.h"
#include "Math/Math.h"
#include "Gpu/Buffer.h"
#include "Gpu/Pipeline/RenderPipeline.h"
#include "Gui/GuiParameter.h"

#include <cstdint>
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

    // Instanz-Buffer fuer das Instanced-Rendering: ein Eintrag pro Atom.
    // Der Compute-Shader (publish.comp) schreibt die Daten hinein, der
    // Renderer bindet ihn als zweiten Vertex-Buffer. Der Buffer gehoert der
    // Scene und wird in VulkanWindow::releaseEngine() freigegeben.
    Gpu::Buffer instances{};

    // Anzahl der zu zeichnenden Instanzen. 0 = noch nichts zu zeichnen.
    uint32_t    instanceCount{0};

    // Skaliert die Atompositionen in den sichtbaren Bereich. Die Modellmatrix
    // im Renderer wird damit multipliziert; 1.0 zeichnet unskaliert.
    float       instanceScale{1.0f};
    //------------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu::Graphics -------------------------------------------------------------------------------------------   