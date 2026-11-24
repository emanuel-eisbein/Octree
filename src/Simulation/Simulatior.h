#pragma once

#include "Simulation/Parameter.h"

#include <cstdint>
#include <thread>
#include <vulkan/vulkan_core.h>

namespace Gpu
{
    class VulkanEngine;
}

namespace Gpu::Pipeline
{
    class ComputePipeline;
}

namespace Simulation { //-----------------------------------------------------------------------------------------------

// Kleine Compute-Simulation auf einem eigenen Thread.
//
// Der Thread summiert 1024 Floats mit einem Compute-Shader (sum.comp) und
// liest das Ergebnis ueber einen host-sichtbaren Buffer zurueck. Die
// Vulkan-Ressourcen (Pipeline, Buffer, Descriptor-Set, Command-Buffer, Fence)
// werden in init() auf dem aufrufenden (GUI-)Thread angelegt, also bevor der
// Worker startet.
//
// Queue-Zugriff: Die Simulation submitted ausschliesslich auf der eigenen
// Compute-Queue aus VulkanEngine. Graphics- und Compute-Queue sind getrennt,
// deshalb braucht es keine gemeinsame Sperre mit dem Renderer.
class Simulatior
{
    using VulkanEngine    = Gpu::VulkanEngine;
    using ComputePipeline = Gpu::Pipeline::ComputePipeline;

    public:

        static constexpr uint32_t kElementCount  = 1024;
        static constexpr uint32_t kLocalSize     = 64;
        static constexpr uint32_t kGroupCount    = kElementCount / kLocalSize;
        static constexpr uint32_t kSleepMillis   = 100;
        //--------------------------------------------------------------------------------------------------------------

        Simulatior(Parameter* param, VulkanEngine* engine);
        ~Simulatior();
        //--------------------------------------------------------------------------------------------------------------

        Simulatior(const Simulatior&)             = delete;
        Simulatior(Simulatior&&)                  = delete;
        Simulatior& operator =(const Simulatior&) = delete;
        Simulatior& operator =(Simulatior&&)      = delete;
        //--------------------------------------------------------------------------------------------------------------

        // Startet bzw. stoppt den Worker-Thread. stop() wartet, bis der Thread
        // fertig ist; danach greift niemand mehr auf die Vulkan-Handles zu.
        void start();
        void stop();
        //--------------------------------------------------------------------------------------------------------------

    private:

        void run();
        //--------------------------------------------------------------------------------------------------------------

        std::thread     mThread{};
        Parameter*      mParameter{nullptr};
        VulkanEngine*   mEngine{nullptr};
        //--------------------------------------------------------------------------------------------------------------
};

} // namespace Simulation ----------------------------------------------------------------------------------------------
