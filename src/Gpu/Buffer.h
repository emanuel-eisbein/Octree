
#pragma once

#include <vulkan/vulkan_core.h>

namespace Gpu {

struct Buffer
{
    VkBuffer       buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    void*          mappedMemory = nullptr;
    VkDeviceSize   size = 0;
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
