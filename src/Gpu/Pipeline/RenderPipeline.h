#pragma once

#include "Gpu/Rendering/Vertices.h"

#include <vulkan/vulkan_core.h>

namespace Gpu::Pipeline {

class PipelineFactory;
//----------------------------------------------------------------------------------------------------------------------

// Eine gebaute Grafik-Pipeline samt Layout.
//
// Das Objekt entsteht immer ueber eine PipelineFactory und haelt einen Zeiger
// auf sie. Die Factory zerstoert die Vulkan-Handles, sobald die RenderPipeline
// zerstoert wird (~RenderPipeline -> PipelineFactory::destroy). Daraus folgt:
// Die Factory muss laenger leben als jede Pipeline, die sie erzeugt hat.
class RenderPipeline
{
    friend PipelineFactory;

    public:

        using Type = Rendering::VertexFormat;
        //--------------------------------------------------------------------------------------------------------------

        explicit RenderPipeline(PipelineFactory* parent = nullptr, Type type = Type::NoVertex);
        ~RenderPipeline();
        //--------------------------------------------------------------------------------------------------------------

        RenderPipeline(const RenderPipeline&) = delete;
        RenderPipeline(RenderPipeline&&) = delete;
        RenderPipeline& operator =(const RenderPipeline&) = delete;
        RenderPipeline& operator =(RenderPipeline&&) = delete;
        //--------------------------------------------------------------------------------------------------------------

        VkPipeline            pipeline()            const {return mPipeline;}
        VkPipelineLayout      layout()              const {return mLayout;}
        //VkDescriptorSetLayout descriptorSetLayout() const {return mDescriptorSetLayout;}
        Type                  type()                const {return mType;}
        //--------------------------------------------------------------------------------------------------------------

    private:

        VkPipeline            mPipeline{VK_NULL_HANDLE};
        VkPipelineLayout      mLayout{VK_NULL_HANDLE};
        //VkDescriptorSetLayout mDescriptorSetLayout{VK_NULL_HANDLE};
        PipelineFactory*      mFactory{nullptr};
        Type                  mType{Type::NoVertex};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu::Pipeline -------------------------------------------------------------------------------------------
