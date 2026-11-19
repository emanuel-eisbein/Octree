#pragma once

#include "Gpu/Meshes/Mesh.h"
#include "Gpu/Vertices.h"

namespace Gpu::Meshes {

// Quad aus zwei Dreiecken. Welche Vertex-Daten hochgeladen werden, entscheidet
// das VertexFormat:
//
//   RenderPCVertx   -> Position + Farbe, passt zu triangle.vert/frag
//   RenderPTCVertex -> Position + Texturkoordinate + Farbe, passt zu
//                      textured.vert/frag
class CubeMesh: public Mesh
{
    public:

        CubeMesh
        (
            VkDevice device, 
            VkPhysicalDevice physicalDevice,
            VkCommandPool pool,
            VkQueue queue,
            VertexFormat format
        )
        : Mesh(device, physicalDevice, pool, queue, format)
        {
            mMeshTyp = MeshTyp::CubeMesh;
        }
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
