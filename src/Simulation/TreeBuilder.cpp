#include "TreeBuilder.h"


#include "Gpu/Buffer.h"
#include "Gpu/BufferFactory.h"
#include "Gpu/VulkanEngine.h"
//#include "Gpu/ComputeContext.h"
#include "Simulation/Structures.h"
#include "Simulation/Atom2OctantPass.h"

#include <cassert>
#include <cstdint>
#include <memory>
#include <vector>
#include <vulkan/vulkan_core.h>

namespace { //----------------------------------------------------------------------------------------------------------

Gpu::Buffer buildBuffer(const void* data, uint32_t size, Gpu::VulkanEngine* engine)
{
    assert(engine != nullptr);
    auto* factory = engine->bufferFactory();
    assert(factory != nullptr);
    using Buffer = Gpu::Buffer;

    Buffer staging;
    Buffer out;

    if(!factory->createBuffer
    (
        size, 
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 
        &staging,
        data,
        size
    )) return{};

    if (!factory->createBuffer
    (
        size,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
        &out
    ))
    {
        factory->destroyBuffer(&staging);
        return {};
    }

    if (!factory->copyBuffer
    (
        staging.buffer, 
        out.buffer, 
        size,
        VK_PIPELINE_STAGE_HOST_BIT,
        VK_ACCESS_HOST_WRITE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
        engine->computeQueue(),
        engine->computeQueueFamilyIndex()
    ))
    {
        factory->destroyBuffer(&staging);
        factory->destroyBuffer(&out);
        return{};
    }

    factory->destroyBuffer(&staging);

    return out;
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace ---------------------------------------------------------------------------------------------------------

namespace Simulation { //-----------------------------------------------------------------------------------------------

TreeBuilder::TreeBuilder(const std::vector<Atom>& atoms, VulkanEngine* engine): mEngine(engine)
{
    if(mEngine == nullptr) return;

    mCompute      = mEngine->computeContext();
    mAtom2OctPass = std::make_unique<Atom2OctantPass>(mEngine);

    mNatoms       = atoms.size();
    mAtoms        = buildBuffer(atoms.data(), sizeof(Atom)*atoms.size(), mEngine);
    
    if (mAtoms.buffer == VK_NULL_HANDLE) return;

    std::vector<uint32_t> order(mNatoms);
    for (uint32_t i = 0; i < mNatoms; ++i) order[i] = i;
    mOrder = buildBuffer(order.data(), sizeof(uint32_t) * mNatoms, mEngine);

    if (mOrder.buffer == VK_NULL_HANDLE) 
    {
        mEngine->bufferFactory()->destroyBuffer(&mAtoms);
        return;
    }

}
//----------------------------------------------------------------------------------------------------------------------

TreeBuilder::~TreeBuilder()
{
    assert(mEngine != nullptr);
    auto* fact = mEngine->bufferFactory();
    assert(fact != nullptr);

    fact->destroyBuffer(&mOrder);
    fact->destroyBuffer(&mAtoms);

    mCompute = nullptr;
    mEngine = nullptr;
}
//----------------------------------------------------------------------------------------------------------------------

bool TreeBuilder::buildTree(const std::vector<Atom>& atoms)
{
    return mAtom2OctPass->run(mAtoms, mNatoms, 0, {0.f, 0.f, 0.f});
}
//----------------------------------------------------------------------------------------------------------------------


//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
