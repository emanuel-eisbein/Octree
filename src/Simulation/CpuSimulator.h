#pragma once

#include "Simulation/Structures.h"

#include <glm/fwd.hpp>
#include <thread>
#include <vector>
#include <random>

namespace Simulation { //-----------------------------------------------------------------------------------------------

class Parameter;

// Compute-Simulation auf einem eigenen Thread.
//
// Der Thread erzeugt die Atome und laedt sie in einen Storage-Buffer.
// Anschliessend sortiert sortAtomsOnGpu() die Atome und baut den Oktree
// komplett auf der GPU; publish.comp kopiert die sortierten Atome in den
// Output-Buffer. Der Output-Buffer gehoert der Scene und wird dort als
// Instanz-Buffer fuer das Rendering benutzt - die Daten verlassen die GPU
// also nicht.
//
// Queue-Zugriff: Die Simulation submitted ausschliesslich auf der eigenen
// Compute-Queue aus VulkanEngine. Graphics- und Compute-Queue sind getrennt,
// deshalb braucht es keine gemeinsame Sperre mit dem Renderer.
class CpuSimulator
{
    using Atoms    = std::vector<Atom>;
    using Branches = std::vector<Branch>;
    using Levels   = std::vector<Level>;
    using Floats   = std::vector<float>;
    //------------------------------------------------------------------------------------------------------------------

    public:

        // Simulator merkt sich nur die Handles und schreibt per Compute hinein.
        CpuSimulator(Parameter* param);
        ~CpuSimulator();
        //--------------------------------------------------------------------------------------------------------------

        CpuSimulator(const CpuSimulator&)             = delete;
        CpuSimulator(CpuSimulator&&)                  = delete;
        CpuSimulator& operator =(const CpuSimulator&) = delete;
        CpuSimulator& operator =(CpuSimulator&&)      = delete;
        //--------------------------------------------------------------------------------------------------------------

        // Startet bzw. stoppt den Worker-Thread. stop() wartet, bis der Thread
        // fertig ist; danach greift niemand mehr auf die Vulkan-Handles zu.
        void start();
        void stop();
        //--------------------------------------------------------------------------------------------------------------
    
    private:

        void run();
        void inizialise();
        void genNormalDistribution();
        void buildTree();
        void calculateCenterOfMass(const Atoms& atoms);
        void step();
        void calculateAcceleration(Atom& atom);
        void firstIntegral(); 
        void secondIntegral(); 
        float reduceMaxError();
        void integrateVelosseties();
        //--------------------------------------------------------------------------------------------------------------

        std::thread     mThread{};
        Parameter*      mParameter{nullptr};
        std::mt19937    mRandom;
        //--------------------------------------------------------------------------------------------------------------

        Atoms    mAtoms;
        Atoms    mNextAtoms;
        Branches mBranches;
        Levels   mLevels;
        Floats   mErrors;
        //--------------------------------------------------------------------------------------------------------------

        // local parameter
        float mTheta{0.5};
        float mDt{1e-3};
        Math::vec3 mBox;
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
