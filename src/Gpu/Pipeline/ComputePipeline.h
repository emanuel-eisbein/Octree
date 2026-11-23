#pragma once

#include <vulkan/vulkan.h>

namespace Gpu::Pipeline {

class PipelineFactory;
//----------------------------------------------------------------------------------------------------------------------

// Eine gebaute Compute-Pipeline samt Layout.
//
// Das Objekt entsteht immer ueber eine PipelineFactory und haelt einen Zeiger
// auf sie. Die Factory zerstoert die Vulkan-Handles, sobald die ComputePipeline
// zerstoert wird (~ComputePipeline -> PipelineFactory::destroy). Daraus folgt:
// Die Factory muss laenger leben als jede Pipeline, die sie erzeugt hat.
class ComputePipeline
{
    friend PipelineFactory;

    public:

        explicit ComputePipeline(PipelineFactory* parent);
        ~ComputePipeline();
        //--------------------------------------------------------------------------------------------------------------

        ComputePipeline(const ComputePipeline&) = delete;
        ComputePipeline(ComputePipeline&&) = delete;
        ComputePipeline& operator =(const ComputePipeline&) = delete;
        ComputePipeline& operator =(ComputePipeline&&) = delete;
        //--------------------------------------------------------------------------------------------------------------

        VkPipeline            pipeline()            const {return mPipeline;}
        VkPipelineLayout      layout()              const {return mLayout;}
        //--------------------------------------------------------------------------------------------------------------

    private:

        VkPipeline            mPipeline{VK_NULL_HANDLE};
        VkPipelineLayout      mLayout{VK_NULL_HANDLE};
        PipelineFactory*      mFactory{nullptr};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu::Pipeline -------------------------------------------------------------------------------------------
