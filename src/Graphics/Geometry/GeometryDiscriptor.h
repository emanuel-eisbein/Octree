#pragma once

#include "Graphics/Vertices.h"

#include <string>

namespace Graphics::Geometry { //---------------------------------------------------------------------------------------

struct GeometryDiscriptor
{
    enum class MeshTyp
    {
        NoType       = 0,
        //TriangleMesh = 1,
        QuadMesh     = 2,
        CubeMesh     = 3,
        SphereMesh   = 4
    } meshType{MeshTyp::NoType};
    //------------------------------------------------------------------------------------------------------------------

    VertexFormat vertexType{VertexFormat::NoVertex};
    //------------------------------------------------------------------------------------------------------------------

    std::string texturePath{};
    //------------------------------------------------------------------------------------------------------------------

    int param{0};
    //------------------------------------------------------------------------------------------------------------------

    // true: Die Pipeline erwartet zusaetzlich einen Instanz-Buffer
    // (Binding 1, VK_VERTEX_INPUT_RATE_INSTANCE) mit RenderInstanceVertex-
    // Daten. Das Mesh selbst bleibt im normalen Vertex-Format.
    bool instanced{false};
    //------------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Graphics::Geometry --------------------------------------------------------------------------------------
