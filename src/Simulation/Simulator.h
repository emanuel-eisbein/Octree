#pragma once

#include "Gpu/Buffer.h"
#include "Simulation/Parameter.h"

#include <cstdint>
#include <memory>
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

class Atom2OctantPass;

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

    public:

        static constexpr uint32_t kLocalSize = 64;
        //--------------------------------------------------------------------------------------------------------------

        // outputBuffer kommt von der Scene und bleibt dort im Besitz. Der
        // Simulator merkt sich nur die Handles und schreibt per Compute hinein.
        Simulator(Parameter* param, VulkanEngine* engine, const Gpu::Buffer& outputBuffer);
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
        //--------------------------------------------------------------------------------------------------------------

        // Nicht besitzender Handle auf den Instanz-Buffer der Scene.
        Gpu::Buffer output() const {return mOutput;}
        uint32_t    outputCount() const;
        //--------------------------------------------------------------------------------------------------------------

    private:

        void run();
        bool createPublishPipeline();
        bool puplishOutPut();
        //--------------------------------------------------------------------------------------------------------------

        std::thread     mThread{};
        Parameter*      mParameter{nullptr};
        VulkanEngine*   mEngine{nullptr};
        ComputeContext* mCompute{nullptr};   // gehoert der VulkanEngine
        //--------------------------------------------------------------------------------------------------------------

        Gpu::Buffer     mAtoms{};    // gehoert dem Simulator
        Gpu::Buffer     mBranches{}; // gehoert dem Simulator, entsteht auf der GPU
        Gpu::Buffer     mOutput{};   // gehoert der Scene
        uint32_t        mAtomCount{0};
        //--------------------------------------------------------------------------------------------------------------

        std::unique_ptr<ComputePipeline> mPublishPipeline{};
        std::unique_ptr<Atom2OctantPass> mAtom2Octant{};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
