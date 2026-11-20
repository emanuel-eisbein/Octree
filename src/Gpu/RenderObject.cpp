
#include "RenderObject.h"

#include "Gpu/VulkanEngine.h"
#include "Gpu/Vertices.h"
#include "Gpu/Meshes/QuadMesh.h"
#include <memory>

using namespace Gpu;

RenderObject::RenderObject(VulkanEngine* engine) : mEngine(engine)
{
    if (mEngine == nullptr || !mEngine->isValid()) 
    {
        mEngine = nullptr;
    }

    mMesh.reset(std::make_unique<Meshes::QuadMesh>(mEngine, VertexFormat::RenderPCVertex));
}
//----------------------------------------------------------------------------------------------------------------------

RenderObject::~RenderObject()
{

}
//----------------------------------------------------------------------------------------------------------------------
