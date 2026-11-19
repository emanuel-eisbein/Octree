
#include "RenderPipeline.h"
#include "Gpu/PipelineFactory.h"

using namespace Gpu;

RenderPipeline::~RenderPipeline()
{
    if(mFactory != nullptr)
    {
        mFactory->destroy(this);
    }
}
//-------------------------------------------------------------------------------------------------------------------------------