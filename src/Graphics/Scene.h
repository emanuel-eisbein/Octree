#pragma once

#include "Graphics/RenderObject.h"
#include "Math/Math.h"
#include "Gpu/Buffer.h"
#include "Gpu/Pipeline/RenderPipeline.h"
#include "Gui/GuiParameter.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace Gpu
{
    class BufferFactory;
}

namespace Graphics { //-------------------------------------------------------------------------------------------------

struct Scene
{
    using Objects     = std::vector<std::unique_ptr<RenderObject> >;
    using Pipeline    = Gpu::Pipeline::RenderPipeline;
    using PipelinePtr = std::unique_ptr<Pipeline>;
    using Light       = Gui::LightParameter;
    //------------------------------------------------------------------------------------------------------------------

    // Gibt den Instanz-Buffer frei. Die Factory muss beim Zerstoeren noch
    // leben; MainApp zerstoert die Szenen deshalb vor Fenster und Engine.
    ~Scene();
    //------------------------------------------------------------------------------------------------------------------
    
    Objects     objects{};
    Math::mat4  perspectivView{Math::identity()};
    PipelinePtr pipeline{nullptr};
    Light*      light{nullptr};    

    // true: Die Pipeline erwartet den Instanz-Buffer (Binding 1). Die
    // Default-Szene zeichnet dieselbe Kugel ohne Instanzen.
    bool        instanced{false};

    // Instanz-Buffer fuer das Instanced-Rendering: ein Eintrag pro Atom.
    // Der Compute-Shader (publish.comp) schreibt die Daten hinein, der
    // Renderer bindet ihn als zweiten Vertex-Buffer. Der Buffer gehoert der
    // Scene und wird im Destruktor ueber bufferFactory freigegeben.
    Gpu::Buffer instances{};

    // Nicht besitzende Factory zum Freigeben von instances. Darf nullptr sein.
    Gpu::BufferFactory* bufferFactory{nullptr};

    // Anzahl der zu zeichnenden Instanzen. 0 = noch nichts zu zeichnen.
    uint32_t    instanceCount{0};

    // Skaliert den Kugelradius der Instanzen in den sichtbaren Bereich.
    float       instanceScale{1.0f};
    //------------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu::Graphics -------------------------------------------------------------------------------------------   