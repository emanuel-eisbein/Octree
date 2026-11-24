#include "ComputePipeline.h"

#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/VulkanEngine.h"

using namespace Gpu::Pipeline;

ComputePipeline::ComputePipeline(PipelineFactory* parent, Engine* engine)
    : mFactory(parent)
{
    if(!createDescriptoeSetLayout(engine))
    {
        // throw runtime error

    }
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

bool ComputePipeline::createDescriptoeSetLayout(Engine* engine)
{
    // descriptorset bauen und wenn erfolgreich true zurückgeben
    return false;
}
//----------------------------------------------------------------------------------------------------------------------
