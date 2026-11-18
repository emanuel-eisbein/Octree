#pragma once

#include "Gpu/Buffer.h"
#include <vulkan/vulkan_core.h>

namespace Gpu {

class BufferFactory
{
    public:

        explicit BufferFactory(VkInstance instance, VkDevice device) noexcept;// : mWindow(window) {};
        ~BufferFactory();
        //--------------------------------------------------------------------------------------------------------------

        bool isValid() const {return mIsValid;}
        //--------------------------------------------------------------------------------------------------------------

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

        bool copyBuffer
        (
            VkBuffer source, 
            VkBuffer destination, 
            VkDeviceSize size,
            VkCommandPool commandPool,
            VkQueue queue
        );
        //--------------------------------------------------------------------------------------------------------------
        
        void destroyBuffer(Buffer* buffer);
        //--------------------------------------------------------------------------------------------------------------

    private:

        VkInstance                       mInstance{VK_NULL_HANDLE};
        VkDevice                         mDevice{VK_NULL_HANDLE};
        VkPhysicalDeviceMemoryProperties mMemoryProperties{};
        bool                             mIsValid{false};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
