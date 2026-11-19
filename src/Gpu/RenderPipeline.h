
#pragma once

#include "Gpu/Vertices.h"

#include <vulkan/vulkan_core.h>

namespace Gpu {

class PipelineFactory;
//----------------------------------------------------------------------------------------------------------------------

class RenderPipeline
{
    friend PipelineFactory;

    public:

        using Type = Gpu::VertexFormat;
        //--------------------------------------------------------------------------------------------------------------

        explicit RenderPipeline(PipelineFactory* parent = nullptr, Type type = Type::NoVertex);
        //--------------------------------------------------------------------------------------------------------------

        VkPipelineLayout layout()   const {return mLayout;}
        VkPipeline       pipeline() const {return mPipeline;}
        //--------------------------------------------------------------------------------------------------------------

        //void destroy();// {if(mFactory != nullptr) mFactory->destroy(this);}
        //--------------------------------------------------------------------------------------------------------------

        ~RenderPipeline();
        //--------------------------------------------------------------------------------------------------------------

    private:
    
        VkPipeline       mPipeline{VK_NULL_HANDLE};
        VkPipelineLayout mLayout{VK_NULL_HANDLE};
        PipelineFactory* mFactory{nullptr};
        Type             mType;
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
