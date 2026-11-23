#pragma once

#include "Gpu/Meshes/Mesh.h"
#include "Graphics/Geometry/Icosphere.h"
//#include "Gpu/Vertices.h"
//#include "Gpu/VulkanEngine.h"

namespace Gpu::Meshes {

// Quad aus zwei Dreiecken. Welche Vertex-Daten hochgeladen werden, entscheidet
// das VertexFormat:
//
//   RenderPCVertx   -> Position + Farbe, passt zu triangle.vert/frag
//   RenderPTCVertex -> Position + Texturkoordinate + Farbe, passt zu
//                      textured.vert/frag
class IcosphereMesh: public Mesh
{
    using Icosphere = Graphics::Geometry::Icosphere;
    
    public:

        IcosphereMesh(const VulkanEngine* engine, VertexFormat format, int order)
        : Mesh(engine, format)
        , mSphere(order){}
        //--------------------------------------------------------------------------------------------------------------
        
        void init() override;
        //--------------------------------------------------------------------------------------------------------------

    private:

        void createVertexBuffer();
        void createIndexBuffer();

        Icosphere mSphere;
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
