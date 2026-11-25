#pragma once

#include "Gpu/Buffer.h"
#include "Gpu/VulkanEngine.h"

namespace Gpu {

class VulkanEngine;

// Erzeugt Buffer samt Speicher und gibt beides wieder frei.
//
// Die Klasse besitzt selbst keine Vulkan-Objekte, sondern merkt sich nur
// Device und Physical Device. Buffer, die hier erzeugt wurden, muessen per
// destroyBuffer() zurueckgegeben werden - der Destruktor raeumt sie nicht
// automatisch auf, weil Buffer nur ein Handle-Container ist.
class BufferFactory
{
    public:

        // physicalDevice kommt von QVulkanWindow::physicalDevice(). Frueher
        // wurde hier das erste Geraet der Instance genommen. Das ist falsch,
        // sobald setPhysicalDeviceIndex() ein anderes Geraet waehlt: Die
        // Speichertypen des einen Geraets gelten nicht fuer das andere.
        BufferFactory(VkDevice device, VkPhysicalDevice physicalDevice, VulkanEngine* engine) noexcept;
        ~BufferFactory();
        BufferFactory(const BufferFactory&) = delete;
        BufferFactory(BufferFactory&&) = delete;
        BufferFactory& operator =(const BufferFactory&) = delete;
        BufferFactory& operator =(BufferFactory&&) = delete;
        //--------------------------------------------------------------------------------------------------------------

        bool isValid() const {return mIsValid;}
        //--------------------------------------------------------------------------------------------------------------

        // Legt Buffer und Speicher an. Schlaegt ein Schritt fehl, werden die
        // bereits erzeugten Ressourcen wieder freigegeben und false geliefert;
        // out ist danach leer. Ein bereits belegter Buffer muss vorher per
        // destroyBuffer() freigegeben werden, sonst gehen seine Handles
        // verloren. data != nullptr fuellt den Buffer direkt per vkMapMemory
        // (nur bei HOST_VISIBLE sinnvoll).
        //
        // queueFamilyIndices/queueFamilyIndexCount > 0 erzeugt den Buffer mit
        // VK_SHARING_MODE_CONCURRENT fuer diese Familien. Das ist fuer Buffer
        // noetig, die von der Compute- und der Graphics-Queue benutzt werden
        // (z. B. der Instanz-Buffer): Sonst muesste vor jedem Wechsel ein
        // Ownership-Transfer her. Ohne Angabe bleibt es bei EXCLUSIVE.
        bool createBuffer
        (
            VkDeviceSize size, 
            VkBufferUsageFlags usage,
            VkMemoryPropertyFlags memoryProperties, 
            Buffer* out,
            const void* data = nullptr, 
            VkDeviceSize dataSize = 0,
            const uint32_t* queueFamilyIndices = nullptr,
            uint32_t queueFamilyIndexCount = 0
        );
        //--------------------------------------------------------------------------------------------------------------

        // Kopiert source nach destination und wartet, bis die Kopie fertig ist.
        //
        // Die Methode ist nicht auf Grafik-Buffer festgelegt: srcStageMask/
        // srcAccessMask beschreiben, wodurch die Quelldaten vorher verfuegbar
        // wurden (bei einem per memcpy gefuellten Staging-Buffer z. B.
        // VK_PIPELINE_STAGE_HOST_BIT / VK_ACCESS_HOST_WRITE_BIT). dstStageMask/
        // dstAccessMask beschreiben, wie der Ziel-Buffer danach benutzt wird -
        // fuer Compute also z. B. VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT mit
        // VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT.
        //
        // queueFamilyIndex muss zur uebergebenen Queue passen. Die Methode legt
        // fuer den Transfer einen temporaeren Command-Pool dieser Familie an
        // und gibt ihn danach wieder frei; dadurch funktioniert sie auch mit
        // der Compute-Queue, die eine andere Familie als die Graphics-Queue
        // haben kann.
        bool copyBuffer
        (
            VkBuffer               source,
            VkBuffer               destination,
            VkDeviceSize           size,
            VkPipelineStageFlags   srcStageMask,
            VkAccessFlags          srcAccessMask,
            VkPipelineStageFlags   dstStageMask,
            VkAccessFlags          dstAccessMask,
            VkQueue                queue,
            uint32_t               queueFamilyIndex
        );
        //--------------------------------------------------------------------------------------------------------------
        
        void destroyBuffer(Buffer* buffer);
        //--------------------------------------------------------------------------------------------------------------

    private:

        VulkanEngine*                    mEngine{nullptr};
        VkDevice                         mDevice{VK_NULL_HANDLE};
        VkPhysicalDeviceMemoryProperties mMemoryProperties{};
        bool                             mIsValid{false};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
