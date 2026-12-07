#pragma once

#include "Simulation/Parameter.h"
#include "Simulation/Structures.h"

#include "Gpu/Buffer.h"
#include "Gpu/GpuArray.hpp"

#include <memory>
#include <string>
#include <thread>
#include <vulkan/vulkan_core.h>

namespace Gpu
{
    class VulkanEngine;
    class ComputeContext;
}

namespace Gpu::Pipeline
{
    class ComputePipeline;
}

namespace Simulation { //-----------------------------------------------------------------------------------------------

class TreeBuilder;
class Averager;
class EnerGrad;
class InputOutputManager;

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
class Simulator
{
    using VulkanEngine    = Gpu::VulkanEngine;
    using ComputePipeline = Gpu::Pipeline::ComputePipeline;
    using ComputeContext  = Gpu::ComputeContext;
    using TreeBuilderPtr  = std::unique_ptr<TreeBuilder>;
    using AveragerPtr     = std::unique_ptr<Averager>;
    using EnerGradPtr     = std::unique_ptr<EnerGrad>;
    using PipelinePtr     = std::unique_ptr<ComputePipeline>;
    using InputOutputPtr  = std::unique_ptr<InputOutputManager>;
    //------------------------------------------------------------------------------------------------------------------

    using CpuAtoms        = std::vector<Atom>;
    using CpuBranches     = std::vector<GpuBranch>;
    using Buffer          = Gpu::Buffer;
    using GpuCapture      = Gpu::GpuArray<Atom>;
    //------------------------------------------------------------------------------------------------------------------

    public:
        
        Simulator(Parameter* param, VulkanEngine* engine);
        ~Simulator();
        //--------------------------------------------------------------------------------------------------------------

        Simulator(const Simulator&)             = delete;
        Simulator(Simulator&&)                  = delete;
        Simulator& operator =(const Simulator&) = delete;
        Simulator& operator =(Simulator&&)      = delete;
        //--------------------------------------------------------------------------------------------------------------

        // Startet bzw. stoppt den Worker-Thread. stop() wartet, bis der Thread
        // fertig ist; danach greift niemand mehr auf die Vulkan-Handles zu.
        void start();
        void stop();
        bool swapInstances(Buffer& buffer);
        //--------------------------------------------------------------------------------------------------------------

        // Laedt eine xyz-Datei, baut Puffer und Baum neu und veroeffentlicht
        // den Zustand fuer die Szene. Nur bei gestoppter Simulation aufrufen;
        // bei einem Lesefehler bleibt der bisherige Zustand erhalten.
        bool loadFromFile(const std::string& path);
        //--------------------------------------------------------------------------------------------------------------

        // Schreibt den zuletzt berechneten Atomzustand im Snapshot-Format.
        // Nur bei gestoppter Simulation aufrufen.
        bool saveToFile(const std::string& path);
        //--------------------------------------------------------------------------------------------------------------

    private:

        bool buildBuffers();
        void releaseBuffers();
        void createPipelines();

        void run();
        bool initialise();
        bool initialiseFromAtoms();
        bool captureAtoms(CpuAtoms& atoms);

        void writeSnapshotIfDue(uint32_t step);
        void wrapPositions();
        void step();
        void firstIntegral();
        void secondIntegral();
        void updateTimestep(int correctorPasses, float maxAcceleration);
        void integrateVelocities();
        //--------------------------------------------------------------------------------------------------------------

        std::thread     mThread{};
        Parameter*      mParameter{nullptr};
        VulkanEngine*   mEngine{nullptr};
        ComputeContext* mCompute{nullptr};   // gehoert der VulkanEngine
        //--------------------------------------------------------------------------------------------------------------

        PipelinePtr    mFirstIntegralPipeline{};
        PipelinePtr    mSecondIntegralPipeline{};
        PipelinePtr    mIntegrateVelocitiesPipeline{};
        PipelinePtr    mWrapPositionsPipeline{};
        //--------------------------------------------------------------------------------------------------------------

        TreeBuilderPtr mTreeBuilder{nullptr};
        AveragerPtr    mAverager{nullptr};
        EnerGradPtr    mEnerGrad{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        CpuAtoms    mCpuAtoms{};
        Buffer      mGpuAtoms{};
        Buffer      mSortedGpuAtoms{};
        Buffer      mNextGpuAtoms{};
        Buffer      mGpuErrors{};
        CpuBranches mCpuBranches{};
        Buffer      mGpuBranches{};
        //--------------------------------------------------------------------------------------------------------------
 
        Buffer      mGpuInstances{};
        GpuCapture  mGpuCapture;
        InputOutputPtr mInputOutput{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        // local parameter
        float       mTheta{0.5};
        float       mDt{1e-3};
        Math::vec3  mBox;

        // Adaptive Zeitschrittweite. mAdaptiveDt ist der Wert fuer den
        // naechsten Schritt; mRequestedDt erkennt Laufzeit-Aenderungen an
        // Parameter::dt. mAverageIterations glaettet die Korrektor-Zahl.
        float       mAdaptiveDt{5e-4f};
        float       mRequestedDt{5e-4f};
        float       mAverageIterations{2.f};
        bool        mAdaptiveDtInitialised{false};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
