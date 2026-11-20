#pragma once

#include "Gpu/Meshes/Mesh.h"
#include "Gpu/Vertices.h"
#include "Gpu/VulkanEngine.h"

namespace Gpu::Meshes {

// Quad aus zwei Dreiecken. Welche Vertex-Daten hochgeladen werden, entscheidet
// das VertexFormat:
//
//   RenderPCVertx   -> Position + Farbe, passt zu triangle.vert/frag
//   RenderPTCVertex -> Position + Texturkoordinate + Farbe, passt zu
//                      textured.vert/frag
class QuadMesh: public Mesh
{
    public:

        QuadMesh(VulkanEngine* engin, VertexFormat format): Mesh(engin, format){}
        //--------------------------------------------------------------------------------------------------------------
        
        void init() override;
        //--------------------------------------------------------------------------------------------------------------

    private:

        void createVertexBuffer();
        void createIndexBuffer();
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
