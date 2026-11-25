#include "Inizialiser.h"
#include "Simulation/Structures.h"
#include "Gpu/BufferFactory.h"
#include <atomic>
#include <cassert>
#include <cmath>
#include <stdexcept>
#include <vulkan/vulkan_core.h>

namespace Simulation { //-----------------------------------------------------------------------------------------------

Initializer::Initializer(Parameter* param, VulkanEngine* engine) 
: mEngine(engine)
, mParameter(param)
, mRandom(std::random_device{}())
{}
//----------------------------------------------------------------------------------------------------------------------

void Initializer::genNormalDistribution()
{
    using namespace Math;

    const auto  nAtoms = mParameter->nAtoms.load(std::memory_order_relaxed);
    const auto  freelength = mParameter->freelength.load(std::memory_order_relaxed);
    const float boxDim = cbrt(1.f*nAtoms) * freelength;
    const auto  box = vec3(boxDim, boxDim, boxDim);
    const float rStandart = 0.5;
    const float rMax2 = boxDim * boxDim * 0.25;

    mParameter->box.store(box, std::memory_order_relaxed);
    mAtoms.clear();
    mAtoms.reserve(nAtoms);

    for (int i = 0; i < nAtoms; ++i) 
    {
        Atom atom;

        while (true)
        {
            float x = std::normal_distribution<float>(0.f, box.x * rStandart)(mRandom);
            float y = std::normal_distribution<float>(0.f, box.y * rStandart)(mRandom);
            float z = std::normal_distribution<float>(0.f, box.z * rStandart)(mRandom);

            vec3 p{x, y, z};

            if( dot(p, p) < rMax2)
            {
                atom.pos = p;
                break;
            }
        }

        mAtoms.push_back(atom);
    }
}
//----------------------------------------------------------------------------------------------------------------------

Initializer::GpuAtoms Initializer::createAtomsBuffer()
{
    assert(mEngine != nullptr);
    assert(mEngine->hasComputeQueue());
    assert(mAtoms.size() > 0);

    // Die tatsaechliche Vektorgroesse ist massgeblich, nicht der Parameter:
    // genNormalDistribution() hat genau diese Anzahl Atome erzeugt. Ein
    // spaeter geaendertes nAtoms darf den Upload nicht auseinanderlaufen
    // lassen.
    const VkDeviceSize size = VkDeviceSize(mAtoms.size()) * sizeof(Atom);

    auto* factory = mEngine->bufferFactory();

    GpuAtoms staging;
    GpuAtoms target;

    if (!factory->createBuffer
    (
        size,
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &staging,
        mAtoms.data(),
        size
    ))
    {
        throw std::runtime_error("Initializer: could not create the staging buffer");
    }

    // 2. Ziel: schneller Device-Speicher (VRAM). TRANSFER_DST kommt dazu,
    //    weil der Inhalt gleich per vkCmdCopyBuffer hineinkopiert wird.
    if (!factory->createBuffer
    (
        size,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
        &target
    ))
    {
        factory->destroyBuffer(&staging);
        throw std::runtime_error("Initializer: could not create the device buffer");
    }

    // 3. Kopieren. Der Staging-Buffer wurde per memcpy geschrieben, deshalb
    //    HOST_WRITE als Quelle. Das Ziel wird anschliessend im Compute-Shader
    //    gelesen und geschrieben - die Barrier muss deshalb bis
    //    COMPUTE_SHADER reichen (nicht bis VERTEX_INPUT wie bei Mesh-Daten).
    //    Der Transfer laeuft auf der Compute-Queue und braucht daher einen
    //    Command-Pool derselben Queue-Familie.
    if (!factory->copyBuffer
    (
        staging.buffer, 
        target.buffer, 
        size, 
        VK_PIPELINE_STAGE_HOST_BIT,
        VK_ACCESS_HOST_WRITE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
        mEngine->computeQueue(),
        mEngine->computeQueueFamilyIndex()
    ))
    {
        factory->destroyBuffer(&staging);
        factory->destroyBuffer(&target);
        throw std::runtime_error("Initializer: could not copy the buffer into device memory");
    }

    factory->destroyBuffer(&staging);

    return target;
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
   