#pragma once

#include "Simulation/InOutPutManager.h"
#include "Simulation/Structures.h"
#include "Math/Math.h"
#include "Graphics/Vertices.h"
#include "Gpu/Buffer.h"

#include <memory>
#include <thread>
#include <vector>
#include <random>

namespace Gpu
{
    class VulkanEngine;
}

namespace Simulation { //-----------------------------------------------------------------------------------------------

class Parameter;
class InOutPutManager;
class OctreeBuilder;

// Reine CPU-Referenzsimulation (Barnes-Hut) auf einem eigenen Thread.
//
// Der Thread erzeugt die Atome, baut einen kompakten BFS-Oktree im
// Hauptspeicher und integriert die Bewegung per Predictor-Corrector.
// Es gibt keine Abhaengigkeit zu Qt oder Vulkan; alle Daten bleiben lokal.
//
// Der Baum wird zu Beginn jedes Schritts neu aufgebaut. Bei diesem Layout
// (zusammenhaengende Atom-Ranges pro Branch) ist der vollstaendige
// Neuaufbau einfacher und schneller als das inkrementelle Wiedereinsortieren
// einzelner Atome: Ein Atom umzusortieren wuerde alle nachfolgenden Ranges
// verschieben und damit ohnehin O(n) kosten.
class CpuSimulator
{
    using Atoms        = std::vector<Atom>;
    using Branches     = std::vector<Branch>;
    using Levels       = std::vector<Level>;
    using Floats       = std::vector<float>;
    using InOutPut     = std::unique_ptr<InOutPutManager>;
    using GpuEngine    = Gpu::VulkanEngine;
    using Instances    = std::vector<Graphics::RenderInstanceVertex>;
    using GpuBuffer    = Gpu::Buffer;
    //------------------------------------------------------------------------------------------------------------------

    public:

        // Der Simulator haelt nur den Parameter-Zeiger; alle Daten bleiben lokal.
        CpuSimulator(Parameter* param, GpuEngine* engine);
        ~CpuSimulator();
        //--------------------------------------------------------------------------------------------------------------

        CpuSimulator(const CpuSimulator&)             = delete;
        CpuSimulator(CpuSimulator&&)                  = delete;
        CpuSimulator& operator =(const CpuSimulator&) = delete;
        CpuSimulator& operator =(CpuSimulator&&)      = delete;
        //--------------------------------------------------------------------------------------------------------------

        // Startet bzw. stoppt den Worker-Thread. stop() wartet, bis der Thread
        // fertig ist.
        void start();
        void stop();
        bool swapInstances(GpuBuffer& buffer);
        //--------------------------------------------------------------------------------------------------------------
    
    private:

        void run();
        void initialise();
        void genNormalDistribution();
        void buildTree();
        void buildGpuTree();
        bool ensureGpuTree(uint32_t atomCount);
        void releaseGpuTree();
        void wrapPositions(Atoms& atoms);
        void calculateCenterOfMass(const Atoms& atoms);
        void step();
        void calculateAcceleration(Atom& atom, const Atoms& atoms);
        void firstIntegral();
        void secondIntegral();
        float reduceMaxError();
        void integrateVelocities();
        void updateInstances();
        //--------------------------------------------------------------------------------------------------------------

        std::thread      mThread{};
        Parameter*       mParameter{nullptr};
        std::mt19937     mRandom;
        InOutPut         mInOutPut{nullptr};
        Instances        mInstances;
        GpuEngine*       mEngine{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        Atoms    mAtoms;
        Atoms    mNextAtoms;
        Atoms    mSortedAtoms;      // Scratch fuer das Umsortieren im Baum
        Branches mBranches;
        Levels   mLevels;
        Floats   mErrors;
        //--------------------------------------------------------------------------------------------------------------

        // Scratch-Puffer, damit der Baum pro Schritt ohne Neuallokation
        // aufgebaut werden kann.
        std::vector<uint32_t> mOrder;
        std::vector<uint32_t> mNextOrder;
        std::vector<uint32_t> mLevel;
        std::vector<uint32_t> mNextLevel;
        //--------------------------------------------------------------------------------------------------------------

        // local parameter
        float mTheta{0.5};
        float mDt{1e-3};
        Math::vec3 mBox;
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
