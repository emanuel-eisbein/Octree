#pragma once

#include "Gpu/Buffer.h"

#include <atomic>
#include <cstdint>
#include <memory>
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

        struct Parameter
        {
            std::atomic<bool> isRunning{false};
        };
        //--------------------------------------------------------------------------------------------------------------

        Simulatior(Parameter* param, VulkanEngine* engine);
        ~Simulatior();
        //--------------------------------------------------------------------------------------------------------------

        Simulatior(const Simulatior&)             = delete;
        Simulatior(Simulatior&&)                  = delete;
        Simulatior& operator =(const Simulatior&) = delete;
        Simulatior& operator =(Simulatior&&)      = delete;
        //--------------------------------------------------------------------------------------------------------------

        // true, wenn Pipeline, Buffer und Descriptor-Set erfolgreich angelegt
        // wurden. start() darf nur dann aufgerufen werden.
        bool isValid() const {return mIsValid;}
        //--------------------------------------------------------------------------------------------------------------

        // Startet bzw. stoppt den Worker-Thread. stop() wartet, bis der Thread
        // fertig ist; danach greift niemand mehr auf die Vulkan-Handles zu.
        void start();
        void stop();
        //--------------------------------------------------------------------------------------------------------------

        // Zuletzt berechnete Summe (nur nach mindestens einem Durchlauf
        // aussagekraeftig).
        float result() const {return mResult;}

    private:

        // Legt Pipeline und alle Buffer/Objekte an. Laeuft auf dem Thread, der
        // den Simulatior konstruiert (im Fenster: GUI-Thread).
        void init();
        //--------------------------------------------------------------------------------------------------------------

        // Gibt alle Vulkan-Handles wieder frei. Muss vor dem VulkanEngine-
        // Destruktor laufen.
        void cleanup();
        //--------------------------------------------------------------------------------------------------------------

        // Ein Compute-Durchlauf: Dispatch, Fence abwarten, Teil-Summen addieren.
        void sum();
        //--------------------------------------------------------------------------------------------------------------

        // Thread-Funktion.
        void run();
        //--------------------------------------------------------------------------------------------------------------

        Parameter*    mParameter{nullptr};
        VulkanEngine* mEngine{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        std::unique_ptr<ComputePipeline> mPipeline{nullptr};
        VkDescriptorSetLayout            mSetLayout{VK_NULL_HANDLE};
        VkDescriptorPool                 mDescriptorPool{VK_NULL_HANDLE};
        VkDescriptorSet                  mDescriptorSet{VK_NULL_HANDLE};
        VkCommandPool                    mCommandPool{VK_NULL_HANDLE};
        VkCommandBuffer                  mCommandBuffer{VK_NULL_HANDLE};
        VkFence                          mFence{VK_NULL_HANDLE};
        Gpu::Buffer                      mInput{};
        Gpu::Buffer                      mOutput{};
        //--------------------------------------------------------------------------------------------------------------

        float mResult{0.0f};
        float mLastLogged{0.0f};
        bool  mHasResult{false};
        bool  mIsValid{false};
        //--------------------------------------------------------------------------------------------------------------

        std::thread mThread{};
        bool        mStarted{false};
        //--------------------------------------------------------------------------------------------------------------
};

} // namespace Simulation ----------------------------------------------------------------------------------------------
