#include "ComputePipeline.h"

#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/VulkanEngine.h"

#include <cstdio>
#include <vector>

using namespace Gpu::Pipeline;

ComputePipeline::ComputePipeline
(
    PipelineFactory*                    parent,
    Engine*                             engine,
    const VkDescriptorSetLayoutBinding* bindings,
    uint32_t                            bindingCount
)
    : mFactory(parent)
{
    mIsValid = createDescriptorResources(engine, bindings, bindingCount);
}
//----------------------------------------------------------------------------------------------------------------------

ComputePipeline::~ComputePipeline()
{
    // Die Factory besitzt die Vulkan-Handles; sie muessen dort freigegeben
    // werden, solange das Device noch lebt. Ist die Factory schon weg (z. B.
    // bei falscher Lebensdauer), darf hier nichts mehr freigegeben werden -
    // ein destroy() waere dann ein Zugriff auf ein zerstoertes Objekt.
    if (mFactory != nullptr)
    {
        mFactory->destroy(this);
        mFactory = nullptr;
    }
}
//----------------------------------------------------------------------------------------------------------------------

bool ComputePipeline::createDescriptorResources
(
    Engine*                             engine,
    const VkDescriptorSetLayoutBinding* bindings,
    uint32_t                            bindingCount
)
{
    if (engine == nullptr || !engine->isValid())
    {
        fprintf(stderr, "ComputePipeline: no valid VulkanEngine\n");
        return false;
    }

    // Ein Shader ohne Descriptor-Bindings braucht weder Layout noch Set.
    if (bindings == nullptr || bindingCount == 0)
    {
        return true;
    }

    VkDevice device = engine->device();

    VkDescriptorSetLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = bindingCount;
    layoutInfo.pBindings    = bindings;

    if (vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &mDescriptorSetLayout) != VK_SUCCESS)
    {
        fprintf(stderr, "ComputePipeline: could not create the descriptor set layout\n");
        return false;
    }

    // Pool-Groessen pro Descriptor-Typ zusammenfassen. Mehrere Bindings
    // desselben Typs teilen sich einen Eintrag.
    std::vector<VkDescriptorPoolSize> poolSizes;

    for (uint32_t i = 0; i < bindingCount; ++i)
    {
        const VkDescriptorSetLayoutBinding& binding = bindings[i];
        bool found = false;

        for (VkDescriptorPoolSize& poolSize : poolSizes)
        {
            if (poolSize.type == binding.descriptorType)
            {
                poolSize.descriptorCount += binding.descriptorCount;
                found = true;
                break;
            }
        }

        if (!found)
        {
            VkDescriptorPoolSize poolSize = {};
            poolSize.type            = binding.descriptorType;
            poolSize.descriptorCount = binding.descriptorCount;
            poolSizes.push_back(poolSize);
        }
    }

    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets       = 1;
    poolInfo.poolSizeCount = uint32_t(poolSizes.size());
    poolInfo.pPoolSizes    = poolSizes.data();

    if (vkCreateDescriptorPool(device, &poolInfo, nullptr, &mDescriptorPool) != VK_SUCCESS)
    {
        fprintf(stderr, "ComputePipeline: could not create the descriptor pool\n");
        return false;
    }

    VkDescriptorSetAllocateInfo allocInfo = {};
    allocInfo.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool     = mDescriptorPool;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts        = &mDescriptorSetLayout;

    if (vkAllocateDescriptorSets(device, &allocInfo, &mDescriptorSet) != VK_SUCCESS)
    {
        fprintf(stderr, "ComputePipeline: could not allocate the descriptor set\n");
        return false;
    }

    return true;
}
//----------------------------------------------------------------------------------------------------------------------
