#pragma once

#include "Graphics/Geometry/GeometryDiscriptor.h"

#include <string>
#include <vulkan/vulkan_core.h>
#include <memory>
#include <mutex>

//----------------------------------------------------------------------------------------------------------------------

namespace Graphics
{
    class RenderObject;    
}
//----------------------------------------------------------------------------------------------------------------------

namespace Gpu {

namespace Pipeline
{
    class PipelineFactory;
}

class BufferFactory;
class ComputeContext;

class VulkanEngine
{
    private:

        using RenderObjectDescr  = Graphics::Geometry::GeometryDiscriptor;
        using RenderObject = Graphics::RenderObject;

        using PipelineFactory    = Pipeline::PipelineFactory;
        using PipelineFactoryPtr = std::unique_ptr<PipelineFactory>;
        using BufferFactoryPtr   = std::unique_ptr<BufferFactory>;
        using RenderObjectPtr    = std::unique_ptr<RenderObject>;
        //--------------------------------------------------------------------------------------------------------------

    public:

        explicit VulkanEngine
        (
            VkDevice              device, 
            VkPhysicalDevice      physicalDevice,
            VkCommandPool         commandPool,
            VkQueue               graphicsQueue,
            uint32_t              graphicsQueueFamilyIndex,
            VkQueue               computeQueue,
            uint32_t              computeQueueFamilyIndex,
            VkRenderPass          renderPass,
            VkSampleCountFlagBits sampleCountFlagBits,
            const std::string&    renderShaderDir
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

        BufferFactory*   bufferFactory()   const noexcept {return mBufferFactory.get();}
        PipelineFactory* pipelineFactory() const noexcept {return mPipelineFactory.get();}
        //--------------------------------------------------------------------------------------------------------------

        RenderObjectPtr createRenderObject(const RenderObjectDescr& descriptor) const;
        //--------------------------------------------------------------------------------------------------------------

        VkDevice         device()         const noexcept {return mDevice;}
        VkPhysicalDevice physicalDevice() const noexcept {return mPhysicalDevice;}
        VkCommandPool    commandPool()    const noexcept {return mCommandPool;}
        VkQueue          graphicsQueue()  const noexcept {return mGraphicsQueue;}
        std::mutex& graphicsQueueMutex()        noexcept {return mGraphicsQueueMutex;}
        uint32_t         graphicsQueueFamilyIndex() const noexcept {return mGraphicsQueueFamilyIndex;}
        //--------------------------------------------------------------------------------------------------------------

        // Eigene Compute-Queue, die VulkanWindow zusaetzlich zur Graphics-Queue
        // anfordert. Sie liegt entweder in einer eigenen Queue-Familie oder in
        // einer zweiten Queue der Graphics-Familie. Dadurch koennen Rendering
        // und Simulation ohne gemeinsame Sperre parallel submitten.
        VkQueue          computeQueue()            const noexcept {return mComputeQueue;}
        uint32_t         computeQueueFamilyIndex() const noexcept {return mComputeQueueFamilyIndex;}
        bool             hasComputeQueue()         const noexcept {return mComputeQueue != VK_NULL_HANDLE;}
        //--------------------------------------------------------------------------------------------------------------

        // Buendelt Command-Pool, Command-Buffer und Fence fuer Compute-Jobs.
        // nullptr, wenn keine Compute-Queue vorhanden ist.
        ComputeContext*  computeContext()          const noexcept {return mComputeContext.get();}
        //--------------------------------------------------------------------------------------------------------------

        VkRenderPass          renderPass()          const noexcept  {return mRenderPass;}
        VkSampleCountFlagBits sampleCountFlagBits() const noexcept  {return mSampleCountFlagBits;}
        const std::string&    renderShaderDir()     const noexcept  {return mRenderShaderDir;}
        VkDescriptorSetLayout textureSetLayout()    const noexcept  {return mTextureSetLayout;}
        VkDescriptorSetLayout lightSetLayout()      const noexcept  {return mLightSetLayout;}
        //--------------------------------------------------------------------------------------------------------------

    private:

        void reset();
        bool createTextureSetLayout() noexcept;
        bool createLightSetLayout() noexcept;
        //--------------------------------------------------------------------------------------------------------------

        VkDevice         mDevice{VK_NULL_HANDLE}; 
        VkPhysicalDevice mPhysicalDevice{VK_NULL_HANDLE};
        VkCommandPool    mCommandPool{VK_NULL_HANDLE};
        std::mutex       mGraphicsQueueMutex;
        VkQueue          mGraphicsQueue{VK_NULL_HANDLE};
        uint32_t         mGraphicsQueueFamilyIndex{0};
        VkQueue          mComputeQueue{VK_NULL_HANDLE};
        uint32_t         mComputeQueueFamilyIndex{0};
        //--------------------------------------------------------------------------------------------------------------
        
        VkRenderPass          mRenderPass{VK_NULL_HANDLE};
        VkSampleCountFlagBits mSampleCountFlagBits{};
        std::string           mRenderShaderDir{};
        VkDescriptorSetLayout mTextureSetLayout{VK_NULL_HANDLE};
        VkDescriptorSetLayout mLightSetLayout{VK_NULL_HANDLE};
        //--------------------------------------------------------------------------------------------------------------
        
        bool             mIsvalid{false};
        //--------------------------------------------------------------------------------------------------------------

        PipelineFactoryPtr mPipelineFactory{nullptr};
        BufferFactoryPtr   mBufferFactory{nullptr};
        std::unique_ptr<ComputeContext> mComputeContext{nullptr};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
