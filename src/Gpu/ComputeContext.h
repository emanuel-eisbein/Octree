#pragma once

#include <vulkan/vulkan_core.h>

#include <cstdint>

namespace Gpu::Pipeline
{
    class ComputePipeline;
}
//----------------------------------------------------------------------------------------------------------------------

namespace Gpu {

// Buendelt die wiederkehrenden Ressourcen eines Compute-Dispatches: Command-
// Pool, Command-Buffer und Fence. Die Klasse besitzt die Queue nicht - Device
// und Queue kommen von aussen und muessen laenger leben als der Context.
//
// Der Aufrufer beschreibt nur noch, was gerechnet werden soll:
//
//   context.begin();
//   context.bind(*pipeline);
//   context.push(&box, sizeof(box));
//   context.dispatch(groups);
//   context.submitAndWait();
//
// Pool und Command-Buffer werden einmal angelegt und pro Dispatch nur
// zurueckgesetzt. submitAndWait() wartet per Fence, damit der Host danach
// gefahrlos Descriptor-Sets neu beschreiben oder Puffer weiterverwenden darf.
class ComputeContext
{
    public:

        ComputeContext(VkDevice device, VkQueue queue, uint32_t queueFamilyIndex);
        ~ComputeContext();
        //--------------------------------------------------------------------------------------------------------------

        ComputeContext(const ComputeContext&)             = delete;
        ComputeContext(ComputeContext&&)                  = delete;
        ComputeContext& operator =(const ComputeContext&) = delete;
        ComputeContext& operator =(ComputeContext&&)      = delete;
        //--------------------------------------------------------------------------------------------------------------

        bool     isValid()          const noexcept {return mIsValid;}
        VkQueue  queue()            const noexcept {return mQueue;}
        uint32_t queueFamilyIndex() const noexcept {return mQueueFamilyIndex;}
        //--------------------------------------------------------------------------------------------------------------

        // Schreibt einen Storage-Buffer in das Descriptor-Set der Pipeline.
        // Das Set gehoert der Pipeline; der Context kennt nur das Device zum
        // Aktualisieren. Darf nicht aufgerufen werden, waehrend ein Submit
        // dieser Pipeline noch laeuft.
        bool setStorageBuffer
        (
            const Pipeline::ComputePipeline& pipeline,
            uint32_t                         binding,
            VkBuffer                         buffer
        );
        //--------------------------------------------------------------------------------------------------------------

        // Beginnt einen neuen Command-Buffer. Setzt den Push-Offset auf 0.
        bool begin();
        //--------------------------------------------------------------------------------------------------------------

        // Bindet Pipeline und Descriptor-Set. Setzt den Push-Offset auf 0.
        void bind(const Pipeline::ComputePipeline& pipeline);
        //--------------------------------------------------------------------------------------------------------------

        // Haengt Push-Constants an. Der Offset waechst automatisch, sodass die
        // Felder in derselben Reihenfolge gepusht werden wie im Shader.
        void push(const void* data, uint32_t size);
        //--------------------------------------------------------------------------------------------------------------

        void dispatch(uint32_t groupCountX, uint32_t groupCountY = 1, uint32_t groupCountZ = 1);
        //--------------------------------------------------------------------------------------------------------------

        // Macht Schreibzugriffe vorheriger Compute-Dispatches fuer spaetere
        // Compute-Dispatches sichtbar. Notwendig, wenn mehrere Passes in
        // getrennten Submits laufen und der naechste Pass die Ergebnisse des
        // vorherigen liest (z. B. beim GPU-Oktree-Sort).
        void computeBarrier();
        //--------------------------------------------------------------------------------------------------------------

        // Beendet den Command-Buffer, submitted ihn und wartet auf den Fence.
        bool submitAndWait();
        //--------------------------------------------------------------------------------------------------------------

    private:

        bool createResources();
        //--------------------------------------------------------------------------------------------------------------

        VkDevice         mDevice{VK_NULL_HANDLE};
        VkQueue          mQueue{VK_NULL_HANDLE};
        uint32_t         mQueueFamilyIndex{0};
        //--------------------------------------------------------------------------------------------------------------

        VkCommandPool    mCommandPool{VK_NULL_HANDLE};
        VkCommandBuffer  mCommandBuffer{VK_NULL_HANDLE};
        VkFence          mFence{VK_NULL_HANDLE};
        //--------------------------------------------------------------------------------------------------------------

        VkPipelineLayout mPipelineLayout{VK_NULL_HANDLE};
        uint32_t         mPushOffset{0};
        //--------------------------------------------------------------------------------------------------------------

        bool             mIsValid{false};
        bool             mIsRecording{false};
        //--------------------------------------------------------------------------------------------------------------
};

} // namespace Gpu -----------------------------------------------------------------------------------------------------
