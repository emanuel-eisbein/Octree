#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>

namespace Gpu 
{
    class VulkanEngine;
}

namespace Gpu::Pipeline {

class PipelineFactory;
//----------------------------------------------------------------------------------------------------------------------

// Eine gebaute Compute-Pipeline samt Layout und eigenem Descriptor-Set.
//
// Das Objekt entsteht immer ueber eine PipelineFactory und haelt einen Zeiger
// auf sie. Die Factory zerstoert die Vulkan-Handles, sobald die ComputePipeline
// zerstoert wird (~ComputePipeline -> PipelineFactory::destroy). Daraus folgt:
// Die Factory muss laenger leben als jede Pipeline, die sie erzeugt hat.
//
// Die Klasse legt aus den uebergebenen Bindings selbst das Descriptor-Set-
// Layout, den Descriptor-Pool und das Descriptor-Set an. Der Aufrufer schreibt
// danach nur noch seine Buffer in descriptorSet(); das Set bleibt bis zum
// Zerstoeren der Pipeline gueltig.
class ComputePipeline
{
    friend PipelineFactory;

    using Engine = Gpu::VulkanEngine;

    public:

        ComputePipeline
        (
            PipelineFactory*                    parent,
            Engine*                             engine,
            const VkDescriptorSetLayoutBinding* bindings,
            uint32_t                            bindingCount
        );
        ~ComputePipeline();
        //--------------------------------------------------------------------------------------------------------------

        ComputePipeline(const ComputePipeline&) = delete;
        ComputePipeline(ComputePipeline&&) = delete;
        ComputePipeline& operator =(const ComputePipeline&) = delete;
        ComputePipeline& operator =(ComputePipeline&&) = delete;
        //--------------------------------------------------------------------------------------------------------------

        // true, wenn Descriptor-Set-Layout, Pool und Set erfolgreich angelegt
        // wurden. Die Pipeline selbst baut die Factory danach.
        bool isValid() const {return mIsValid;}
        //--------------------------------------------------------------------------------------------------------------

        VkPipeline            pipeline()           const {return mPipeline;}
        VkPipelineLayout      layout()             const {return mLayout;}
        VkDescriptorSetLayout descriptorSetLayout() const {return mDescriptorSetLayout;}
        VkDescriptorSet       descriptorSet()      const {return mDescriptorSet;}
        //--------------------------------------------------------------------------------------------------------------

    private:

        // Legt Layout, Pool und Set an. Bei bindingCount == 0 bleibt alles
        // leer; ein Shader ohne Descriptors ist damit ebenfalls abgedeckt.
        bool createDescriptorResources
        (
            Engine*                             engine,
            const VkDescriptorSetLayoutBinding* bindings,
            uint32_t                            bindingCount
        );
        //--------------------------------------------------------------------------------------------------------------

        VkPipeline            mPipeline{VK_NULL_HANDLE};
        VkPipelineLayout      mLayout{VK_NULL_HANDLE};
        VkDescriptorSetLayout mDescriptorSetLayout{VK_NULL_HANDLE};
        VkDescriptorPool      mDescriptorPool{VK_NULL_HANDLE};
        VkDescriptorSet       mDescriptorSet{VK_NULL_HANDLE};
        PipelineFactory*      mFactory{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        bool mIsValid{false};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu::Pipeline -------------------------------------------------------------------------------------------
