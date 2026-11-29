#pragma once

#include "Graphics/Vertices.h"
#include "Simulation/Structures.h"
#include "Gpu/Buffer.h"

#include <cstdint>
#include <vector>

namespace Gpu
{
    class VulkanEngine;
    class ComputeContext;
}
//----------------------------------------------------------------------------------------------------------------------

namespace Simulation { //-----------------------------------------------------------------------------------------------

class InOutPutManager
{
    using VulkanEngine         = Gpu::VulkanEngine;
    using ComputeContext       = Gpu::ComputeContext;
    //------------------------------------------------------------------------------------------------------------------

    using RenderInstanceVertex = Graphics::RenderInstanceVertex;
    using GpuBuffer            = Gpu::Buffer;
    using InstanceCpuBuffer    = std::vector<RenderInstanceVertex>;
    using AtomsCpuBuffer       = std::vector<Atom>;
    //------------------------------------------------------------------------------------------------------------------

    public:

        InOutPutManager(VulkanEngine* engine, uint32_t nInstances);
        ~InOutPutManager();
        //--------------------------------------------------------------------------------------------------------------

        bool isValid() const {return mIsValid;}
        bool swapInstances(GpuBuffer& buffer);
        bool uploadToGpu(const InstanceCpuBuffer& instances);
        //--------------------------------------------------------------------------------------------------------------

    private:

        bool buildStagingBuffer(uint32_t nInstances);
        bool buildGpuBuffer(uint32_t nInstances);
        //--------------------------------------------------------------------------------------------------------------

        bool              mIsValid{false};
        VulkanEngine*     mEngine{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        //InstanceCpuBuffer mCpuInstances;
        GpuBuffer         mGpuStagingInstances;
        GpuBuffer         mGpuInstances;
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------