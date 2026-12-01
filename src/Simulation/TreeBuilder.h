#pragma once

#include "Gpu/Buffer.h"
#include "Simulation/Atom2OctantPass.h"
#include "Simulation/Structures.h"

#include <vector>
#include <memory>

namespace Gpu 
{
    class VulkanEngine;
    class ComputeContext;
}
//----------------------------------------------------------------------------------------------------------------------

namespace Simulation { //-----------------------------------------------------------------------------------------------

class Atom2OctantPass;

class TreeBuilder
{
    using VulkanEngine   = Gpu::VulkanEngine;
    using ComputeContext = Gpu::ComputeContext;
    using Buffer         = Gpu::Buffer;
    using Atom2octPass   = std::unique_ptr<Atom2OctantPass>;
    //------------------------------------------------------------------------------------------------------------------

    public:

        TreeBuilder(const std::vector<Atom>& atoms, VulkanEngine* engine);
        ~TreeBuilder();
        //--------------------------------------------------------------------------------------------------------------

        bool isValid() const {return mIsValid;}
        bool buildTree(const std::vector<Atom>& atoms);
        //--------------------------------------------------------------------------------------------------------------

    private:

        bool            mIsValid{false};
        VulkanEngine*   mEngine{nullptr};
        ComputeContext* mCompute{nullptr}; 
        Atom2octPass    mAtom2OctPass{nullptr};
        //--------------------------------------------------------------------------------------------------------------  

        Buffer   mAtoms{};
        uint32_t mNatoms{0};
        Buffer   mOrder{};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
