#include "RenderPipeline.h"

#include "Gpu/Pipeline/PipelineFactory.h"

using namespace Gpu::Pipeline;

RenderPipeline::RenderPipeline(PipelineFactory* parent, const unsigned sizePushConst[2])
    : mFactory(parent)  
{
    mPushConstantsSize[0] = sizePushConst[0];
    mPushConstantsSize[1] = sizePushConst[1];
}
//----------------------------------------------------------------------------------------------------------------------

RenderPipeline::~RenderPipeline()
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
