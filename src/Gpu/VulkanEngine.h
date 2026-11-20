#pragma once

#include <vulkan/vulkan_core.h>
#include <memory>

namespace Gpu {

namespace Pipeline
{
    class PipelineFactory;
}
//----------------------------------------------------------------------------------------------------------------------

class RennderObject;
class BufferFactory;
//----------------------------------------------------------------------------------------------------------------------

class VulkanEngine
{
    public:

        using PipelineFactoryPtr = std::unique_ptr<Pipeline::PipelineFactory>;
        using BufferFactoryPtr  = std::unique_ptr<BufferFactory>;
        using RenderObjectPtr    = std::unique_ptr<RennderObject>;
        //--------------------------------------------------------------------------------------------------------------

        explicit VulkanEngine
        (
            VkDevice         device, 
            VkPhysicalDevice physicalDevice,
            VkCommandPool    commandPool,
            VkQueue          queue
        );
        //--------------------------------------------------------------------------------------------------------------

        VulkanEngine(const VulkanEngine&)             = delete;
        VulkanEngine(VulkanEngine&&)                  = delete;
        VulkanEngine& operator =(const VulkanEngine&) = delete;
        VulkanEngine& operator =(VulkanEngine&&)      = delete;
        //--------------------------------------------------------------------------------------------------------------

        ~VulkanEngine();
        //--------------------------------------------------------------------------------------------------------------

        bool isValid() const {return mIsvalid;}
        //--------------------------------------------------------------------------------------------------------------

        BufferFactory* bufferFactory() const {return mBufferFactory.get();}
        //--------------------------------------------------------------------------------------------------------------

        //RenderObjectPtr createRenderObject
        //(
        //);
        //--------------------------------------------------------------------------------------------------------------

        VkDevice         device()         const {return mDevice;}
        VkPhysicalDevice physicalDevice() const {return mPhysicalDevice;}
        VkCommandPool    commandPool()    const {return mCommandPool;}
        VkQueue          queue()          const {return mQueue;}
        //--------------------------------------------------------------------------------------------------------------

    private:

        void reset();
        //--------------------------------------------------------------------------------------------------------------

        VkDevice         mDevice{VK_NULL_HANDLE}; 
        VkPhysicalDevice mPhysicalDevice{VK_NULL_HANDLE};
        VkCommandPool    mCommandPool{VK_NULL_HANDLE};
        VkQueue          mQueue{VK_NULL_HANDLE};
        bool             mIsvalid{false};
        //--------------------------------------------------------------------------------------------------------------

        PipelineFactoryPtr mPipelineFactory{nullptr};
        BufferFactoryPtr   mBufferFactory{nullptr};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
