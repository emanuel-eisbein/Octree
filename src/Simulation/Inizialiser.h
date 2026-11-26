#pragma once

#include "Simulation/Parameter.h"
#include "Simulation/Structures.h"
#include "Gpu/Buffer.h"

#include <random>
#include <vector>

namespace Gpu
{
    class VulkanEngine;
}

namespace Simulation { //-----------------------------------------------------------------------------------------------

class Initializer
{
    using VulkanEngine = Gpu::VulkanEngine;
    using Atoms = std::vector<Atom>;
    using Branches = std::vector<Branch>;
    using GpuAtoms = Gpu::Buffer;
    //------------------------------------------------------------------------------------------------------------------

    public:

        Initializer(Parameter* param, VulkanEngine* engine);
        //--------------------------------------------------------------------------------------------------------------

        void genNormalDistribution();
        void sortAtoms();
        GpuAtoms createAtomsBuffer();
        //--------------------------------------------------------------------------------------------------------------

    private:

       Parameter*    mParameter{nullptr}; 
       VulkanEngine* mEngine{nullptr};
       std::mt19937  mRandom;
       Atoms         mAtoms;
       Branches      mBranches;
       //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
   