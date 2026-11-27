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

        // CPU-Referenz: sortiert mAtoms und baut mBranches im Hauptspeicher.
        // Der aktive Pfad ist sortAtomsOnGpu().
        //void sortAtoms();
        //--------------------------------------------------------------------------------------------------------------

        GpuAtoms createAtomsBuffer();
        //--------------------------------------------------------------------------------------------------------------

        // Sortiert den uebergebenen GPU-Atom-Buffer in-place und baut den
        // Oktree komplett auf der GPU auf. Es gibt keinen Readback: Der Host
        // gibt nur Dispatches und Barrieren aus. Rueckgabe ist der Branch-
        // Buffer (leer bei einem Fehler); der Aufrufer besitzt ihn und muss
        // ihn per BufferFactory::destroyBuffer() freigeben.
        GpuAtoms sortAtomsOnGpu(const Gpu::Buffer& atoms);
        //--------------------------------------------------------------------------------------------------------------

        // Anzahl der Atome, die genNormalDistribution() erzeugt hat.
        uint32_t atomCount() const {return uint32_t(mAtoms.size());}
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
   