#pragma once

#include "Gpu/Mesh.h"

namespace Gpu {

class QuadMesh: public Mesh
{
    public:

        QuadMesh
        (
            VkDevice device, 
            VkPhysicalDevice physicalDevice,
            VkCommandPool pool,
            VkQueue queue
        )
        : Mesh(device, physicalDevice, pool, queue)
        {
            mMeshTyp = MeshTyp::QuadMesh;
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
