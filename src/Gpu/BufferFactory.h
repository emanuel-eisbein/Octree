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
        bool createBuffer
        (
            VkDeviceSize size, 
            VkBufferUsageFlags usage,
            VkMemoryPropertyFlags memoryProperties, 
            Buffer* out,
            const void* data = nullptr, 
            VkDeviceSize dataSize = 0
        );
        //--------------------------------------------------------------------------------------------------------------

        // Kopiert per Einmal-Command-Buffer und wartet, bis die Kopie fertig
        // ist. dstAccessMask beschreibt, wie der Ziel-Buffer danach gelesen
        // wird: VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT fuer Vertex-Buffer,
        // VK_ACCESS_INDEX_READ_BIT fuer Index-Buffer. Der Wert landet in der
        // Barrier, die die Kopie fuer den nachfolgenden Draw sichtbar macht.
        bool copyBuffer
        (
            VkBuffer source, 
            VkBuffer destination, 
            VkDeviceSize size,
            VkAccessFlags dstAccessMask,
            VkQueue queue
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
