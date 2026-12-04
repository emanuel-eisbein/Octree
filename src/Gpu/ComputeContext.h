#pragma once

#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace Gpu::Pipeline
{
    class ComputePipeline;
}
//----------------------------------------------------------------------------------------------------------------------

namespace Gpu {

// Buendelt die wiederkehrenden Ressourcen eines Compute-Dispatches. Die
// Klasse besitzt die Queue nicht - Device und Queue kommen von aussen und
// muessen laenger leben als der Context.
//
// Der Aufrufer beschreibt nur noch, was gerechnet werden soll:
//
//   context.begin();
//   context.bind(*pipeline);
//   context.push(&box, sizeof(box));
//   context.dispatch(groups);
//   context.submitAndWait();
//
// Threading
// ---------
// Die Methoden duerfen aus mehreren Threads gleichzeitig aufgerufen werden.
// Jeder Thread bekommt einen eigenen Frame (Command-Pool, Command-Buffer und
// Fence); nur der Submit auf die gemeinsame Queue wird per Mutex
// serialisiert. Dadurch koennen mehrere Threads unabhaengig voneinander
// Kommandos aufnehmen und auf ihr eigenes Fence warten.
//
// Wichtig: begin() bis submitAndWait() eines Threads bilden eine Einheit.
// Zwei Threads duerfen nicht denselben Frame benutzen; das ist durch die
// Zuordnung ueber std::thread::id ausgeschlossen.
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

        // Beginnt einen neuen Command-Buffer fuer den aufrufenden Thread.
        // Setzt den Push-Offset auf 0.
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

        // Wie dispatch(), aber die Workgroup-Anzahl steht in einem Buffer
        // (drei uint32: x, y, z). So kann ein Compute-Pass die naechste
        // Dispatch-Groesse selbst bestimmen.
        void dispatchIndirect(VkBuffer buffer, VkDeviceSize offset = 0);
        //--------------------------------------------------------------------------------------------------------------

        // Macht Schreibzugriffe vorheriger Compute-Dispatches fuer spaetere
        // Compute-Dispatches sichtbar. Notwendig, wenn mehrere Passes in
        // getrennten Submits laufen und der naechste Pass die Ergebnisse des
        // vorherigen liest (z. B. beim GPU-Oktree-Sort).
        void computeBarrier();
        //--------------------------------------------------------------------------------------------------------------

        // Barriere nach einem Pass, der indirekte Dispatch-Parameter (und
        // Level-Daten) fuer den naechsten Pass geschrieben hat. Deckt sowohl
        // den naechsten indirekten Dispatch als auch den folgenden
        // Compute-Shader ab.
        void prepareBarrier();
        //--------------------------------------------------------------------------------------------------------------

        // Kopiert einen Buffer innerhalb des aktuell aufgezeichneten
        // Command-Buffers. Vor und nach der Kopie werden Speicherbarrieren
        // gesetzt: vorherige Compute-Schreibzugriffe auf die Quelle werden
        // sichtbar, das Ziel ist anschliessend wieder fuer Compute lesbar.
        void copyBuffer
        (
            VkBuffer     source,
            VkBuffer     destination,
            VkDeviceSize size,
            VkDeviceSize sourceOffset      = 0,
            VkDeviceSize destinationOffset = 0
        );
        //--------------------------------------------------------------------------------------------------------------

        // Beendet den Command-Buffer, submitted ihn und wartet auf den Fence.
        bool submitAndWait();
        //--------------------------------------------------------------------------------------------------------------

    private:

        // Ein Frame gehoert genau einem Thread. Der Command-Pool wird beim
        // ersten Benutzen des Threads angelegt und beim Zerstoeren des
        // Contexts wieder freigegeben.
        struct Frame
        {
            VkCommandPool    pool{VK_NULL_HANDLE};
            VkCommandBuffer  buffer{VK_NULL_HANDLE};
            VkFence          fence{VK_NULL_HANDLE};

            VkPipelineLayout layout{VK_NULL_HANDLE};
            uint32_t         pushOffset{0};
            bool             recording{false};
        };
        //--------------------------------------------------------------------------------------------------------------

        bool createResources();
        void releaseResources();
        //--------------------------------------------------------------------------------------------------------------

        bool createFrame(Frame& frame);
        void destroyFrame(Frame& frame);
        //--------------------------------------------------------------------------------------------------------------

        // Liefert den Frame des aufrufenden Threads und legt ihn bei Bedarf
        // an. Gibt nullptr zurueck, wenn die Ressourcen nicht angelegt werden
        // konnten.
        Frame* frameForCurrentThread();
        // Liefert den Frame des aufrufenden Threads ohne ihn anzulegen.
        Frame* currentFrame();
        //--------------------------------------------------------------------------------------------------------------

        VkDevice         mDevice{VK_NULL_HANDLE};
        VkQueue          mQueue{VK_NULL_HANDLE};
        uint32_t         mQueueFamilyIndex{0};
        //--------------------------------------------------------------------------------------------------------------

        // Schuetzt mFrames. Die Frame-Zeiger bleiben gueltig, weil die
        // Frames auf dem Heap liegen.
        std::mutex mFrameMutex;
        std::unordered_map<std::thread::id, std::unique_ptr<Frame>> mFrames;
        //--------------------------------------------------------------------------------------------------------------

        // vkQueueSubmit/vkResetFences duerfen nicht gleichzeitig auf derselben
        // Queue bzw. demselben Fence laufen.
        std::mutex mQueueMutex;
        // vkUpdateDescriptorSets ist nicht thread-sicher.
        std::mutex mDescriptorMutex;
        //--------------------------------------------------------------------------------------------------------------

        bool mIsValid{false};
        //--------------------------------------------------------------------------------------------------------------
};

} // namespace Gpu -----------------------------------------------------------------------------------------------------
