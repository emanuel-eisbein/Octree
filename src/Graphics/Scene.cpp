#include "Graphics/Scene.h"
#include "Gpu/BufferFactory.h"

namespace Graphics { //---------------------------------------------------------------------------------------------------

Scene::~Scene()
{
    // Der Instanz-Buffer gehoert der Szene, steckt aber nicht in einem
    // RenderObject. Er muss zurueck an die Factory, solange Device und
    // Factory noch leben.
    if (bufferFactory != nullptr)
    {
        bufferFactory->destroyBuffer(&instances);
    }
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace Graphics -------------------------------------------------------------------------------------------------
