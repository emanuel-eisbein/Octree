#pragma once

#include "Gpu/Meshes/Mesh.h"
#include "Gpu/Rendering/Vertices.h"

#include <string>
#include <vulkan/vulkan_core.h>
#include <memory>

namespace Gpu {

namespace Pipeline
{
    class PipelineFactory;
}
//----------------------------------------------------------------------------------------------------------------------

namespace Rendering
{
    class RenderObject;    
}
//----------------------------------------------------------------------------------------------------------------------

class BufferFactory;

class VulkanEngine
{
    private:

        using VertexFormat = Rendering::VertexFormat;
        using RenderObject = Rendering::RenderObject;

    public:

        using Mesh               = Gpu::Meshes::Mesh;
        using PipelineFactory    = Pipeline::PipelineFactory;
        using PipelineFactoryPtr = std::unique_ptr<PipelineFactory>;
        using BufferFactoryPtr   = std::unique_ptr<BufferFactory>;
        using RenderObjectPtr    = std::unique_ptr<RenderObject>;
        //--------------------------------------------------------------------------------------------------------------

        explicit VulkanEngine
        (
            VkDevice              device, 
            VkPhysicalDevice      physicalDevice,
            VkCommandPool         commandPool,
            VkQueue               queue,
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

        BufferFactory*   bufferFactory()   const {return mBufferFactory.get();}
        PipelineFactory* pipelineFactory() const {return mPipelineFactory.get();}
        //--------------------------------------------------------------------------------------------------------------

        RenderObjectPtr createRenderObject
        ( 
            Mesh::MeshTyp meshType, 
            VertexFormat vertexType, 
            const char* texturePath = nullptr
        );
        //--------------------------------------------------------------------------------------------------------------

        VkDevice         device()         const {return mDevice;}
        VkPhysicalDevice physicalDevice() const {return mPhysicalDevice;}
        VkCommandPool    commandPool()    const {return mCommandPool;}
        VkQueue          queue()          const {return mQueue;}
        //--------------------------------------------------------------------------------------------------------------

        VkRenderPass          renderPass() const    {return mRenderPass;}
        VkSampleCountFlagBits sampleCountFlagBits() {return mSampleCountFlagBits;}
        const std::string&    renderShaderDir()     {return mRenderShaderDir;}
        //--------------------------------------------------------------------------------------------------------------

    private:

        void reset();
        //--------------------------------------------------------------------------------------------------------------

        VkDevice         mDevice{VK_NULL_HANDLE}; 
        VkPhysicalDevice mPhysicalDevice{VK_NULL_HANDLE};
        VkCommandPool    mCommandPool{VK_NULL_HANDLE};
        VkQueue          mQueue{VK_NULL_HANDLE};
        //--------------------------------------------------------------------------------------------------------------
        
        VkRenderPass          mRenderPass{VK_NULL_HANDLE};
        VkSampleCountFlagBits mSampleCountFlagBits{};
        std::string           mRenderShaderDir{};
        //--------------------------------------------------------------------------------------------------------------
        
        bool             mIsvalid{false};
        //--------------------------------------------------------------------------------------------------------------

        PipelineFactoryPtr mPipelineFactory{nullptr};
        BufferFactoryPtr   mBufferFactory{nullptr};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
