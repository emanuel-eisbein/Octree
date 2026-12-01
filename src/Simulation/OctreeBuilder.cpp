#include "Simulation/OctreeBuilder.h"

#include "Gpu/BufferFactory.h"
#include "Gpu/ComputeContext.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/VulkanEngine.h"

#include <cstdio>
#include <cstring>

namespace Simulation { //-----------------------------------------------------------------------------------------------
namespace { //----------------------------------------------------------------------------------------------------------

// Muessen exakt zu den Push-Constant-Bloecken in den Shadern passen.
struct OctreeInitPush
{
    uint32_t atomCount;
    float    rootMinX;
    float    rootMinY;
    float    rootMinZ;
    float    boxX;
    float    boxY;
    float    boxZ;
};
static_assert(sizeof(OctreeInitPush) == 28, "OctreeInitPush must match octreeInit.comp");

struct OctreeLevelPush
{
    uint32_t nodeCount;
    uint32_t level;
};
static_assert(sizeof(OctreeLevelPush) == 8, "OctreeLevelPush must match octreeLevel.comp");
//----------------------------------------------------------------------------------------------------------------------

VkDescriptorSetLayoutBinding makeStorageBinding(uint32_t binding)
{
    VkDescriptorSetLayoutBinding result = {};
    result.binding         = binding;
    result.descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    result.descriptorCount = 1;
    result.stageFlags      = VK_SHADER_STAGE_COMPUTE_BIT;
    return result;
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace ---------------------------------------------------------------------------------------------------------

OctreeBuilder::OctreeBuilder(VulkanEngine* engine) noexcept: mEngine(engine)
{
    if (mEngine == nullptr || mEngine->pipelineFactory() == nullptr) return;

    auto* pipelines = mEngine->pipelineFactory();
    const std::string& shaderDir = mEngine->renderShaderDir();

    // Init: order, branches, frontier, counters
    VkDescriptorSetLayoutBinding initBindings[4];
    for (uint32_t i = 0; i < 4; ++i) initBindings[i] = makeStorageBinding(i);

    mInitPipeline = pipelines->createComputePipeline
    (
        shaderDir + "octreeInit.comp.spv",
        initBindings,
        4,
        sizeof(OctreeInitPush)
    );

    // Level: atoms, order, nextOrder, branches, frontier, nextFrontier, counters
    VkDescriptorSetLayoutBinding levelBindings[7];
    for (uint32_t i = 0; i < 7; ++i) levelBindings[i] = makeStorageBinding(i);

    mLevelPipeline = pipelines->createComputePipeline
    (
        shaderDir + "octreeLevel.comp.spv",
        levelBindings,
        7,
        sizeof(OctreeLevelPush)
    );

    if (mInitPipeline == nullptr || mLevelPipeline == nullptr)
    {
        fprintf(stderr, "OctreeBuilder: could not create the compute pipelines\n");
    }
}
//----------------------------------------------------------------------------------------------------------------------

OctreeBuilder::~OctreeBuilder()
{
    releaseBuffers();
}
//----------------------------------------------------------------------------------------------------------------------

void OctreeBuilder::releaseBuffers()
{
    auto* factory = (mEngine != nullptr) ? mEngine->bufferFactory() : nullptr;

    if (factory != nullptr)
    {
        factory->destroyBuffer(&mOrder[0]);
        factory->destroyBuffer(&mOrder[1]);
        factory->destroyBuffer(&mFrontier[0]);
        factory->destroyBuffer(&mFrontier[1]);
        factory->destroyBuffer(&mBranches);
        factory->destroyBuffer(&mCounters);
        factory->destroyBuffer(&mCountersHost);
    }

    mCapacity     = 0;
    mBranchCount  = 0;
    mOrderCurrent = &mOrder[0];
}
//----------------------------------------------------------------------------------------------------------------------

bool OctreeBuilder::ensureBuffers(uint32_t atomCount)
{
    if (mCapacity == atomCount) return true;

    releaseBuffers();

    auto* factory = (mEngine != nullptr) ? mEngine->bufferFactory() : nullptr;

    if (factory == nullptr) return false;

    const VkDeviceSize orderBytes    = VkDeviceSize(atomCount) * sizeof(uint32_t);

    // Es gibt nie mehr Branches als Atome: Jeder Branch ausser dem Root hat
    // mindestens zwei Atome, und die Ranges sind disjunkt. Die +1 ist der
    // Root.
    const VkDeviceSize branchBytes   = VkDeviceSize(atomCount + 1) * sizeof(Branch);

    // Jeder Knoten einer Ebene hat mindestens zwei Atome, also hoechstens
    // atomCount / 2 Knoten pro Ebene.
    const uint32_t     frontierCount = atomCount / 2u + 2u;
    const VkDeviceSize frontierBytes = VkDeviceSize(frontierCount) * sizeof(Node);

    const VkBufferUsageFlags storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    const VkBufferUsageFlags storageSrc = storage | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;

    auto create = [factory](VkDeviceSize size, VkBufferUsageFlags usage, Gpu::Buffer* out)
    {
        return factory->createBuffer
        (
            size,
            usage,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            out
        );
    };

    const bool created =
        create(orderBytes,    storageSrc, &mOrder[0])    &&
        create(orderBytes,    storageSrc, &mOrder[1])    &&
        create(frontierBytes, storageSrc, &mFrontier[0]) &&
        create(frontierBytes, storageSrc, &mFrontier[1]) &&
        create(branchBytes,   storageSrc, &mBranches)    &&
        create(sizeof(Counters), storageSrc, &mCounters);

    if (!created)
    {
        fprintf(stderr, "OctreeBuilder: could not create the tree buffers\n");
        releaseBuffers();
        return false;
    }

    // Host-Kopie der Zaehler. createBuffer mappt nur, wenn data != nullptr;
    // deshalb wird ein genullter Puffer uebergeben.
    Counters zeros{};

    if (!factory->createBuffer
    (
        sizeof(Counters),
        VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &mCountersHost,
        &zeros,
        sizeof(zeros)
    ))
    {
        fprintf(stderr, "OctreeBuilder: could not create the counter readback buffer\n");
        releaseBuffers();
        return false;
    }

    mCapacity = atomCount;

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

bool OctreeBuilder::readCounters(Counters& counters)
{
    auto* factory = (mEngine != nullptr) ? mEngine->bufferFactory() : nullptr;

    if (factory == nullptr || mCounters.buffer == VK_NULL_HANDLE ||
        mCountersHost.mappedMemory == nullptr)
    {
        return false;
    }

    // Der vorherige Dispatch ist per Fence abgeschlossen; die Kopie braucht
    // deshalb nur noch die Compute-Schreibzugriffe sichtbar zu machen.
    if (!factory->copyBuffer
    (
        mCounters.buffer,
        mCountersHost.buffer,
        sizeof(Counters),
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_ACCESS_SHADER_WRITE_BIT,
        VK_PIPELINE_STAGE_HOST_BIT,
        VK_ACCESS_HOST_READ_BIT,
        mEngine->computeQueue(),
        mEngine->computeQueueFamilyIndex()
    ))
    {
        return false;
    }

    std::memcpy(&counters, mCountersHost.mappedMemory, sizeof(Counters));
    return true;
}
//----------------------------------------------------------------------------------------------------------------------

bool OctreeBuilder::build(const Gpu::Buffer& atoms, uint32_t atomCount, const Math::vec3& box)
{
    if (!isValid() || mEngine == nullptr) return false;

    auto* compute = mEngine->computeContext();
    auto* factory = mEngine->bufferFactory();

    if (compute == nullptr || !compute->isValid() || factory == nullptr) return false;
    if (atoms.buffer == VK_NULL_HANDLE || atomCount == 0) return false;
    if (!ensureBuffers(atomCount)) return false;

    const VkQueue  queue      = mEngine->computeQueue();
    const uint32_t queueIndex = mEngine->computeQueueFamilyIndex();
    const VkDeviceSize orderBytes = VkDeviceSize(atomCount) * sizeof(uint32_t);

    // ---- Init: Permutation, Root, Zaehler ---------------------------------
    if (!compute->setStorageBuffer(*mInitPipeline, 0, mOrder[0].buffer) ||
        !compute->setStorageBuffer(*mInitPipeline, 1, mBranches.buffer) ||
        !compute->setStorageBuffer(*mInitPipeline, 2, mFrontier[0].buffer) ||
        !compute->setStorageBuffer(*mInitPipeline, 3, mCounters.buffer))
    {
        fprintf(stderr, "OctreeBuilder: could not bind the init buffers\n");
        return false;
    }

    const Math::vec3 rootMin = box * -0.5f;

    const OctreeInitPush initPush
    {
        atomCount,
        rootMin.x, rootMin.y, rootMin.z,
        box.x, box.y, box.z
    };

    if (!compute->begin()) return false;

    compute->bind(*mInitPipeline);
    compute->push(&initPush, sizeof(initPush));
    compute->dispatch((atomCount + kLocalSize - 1) / kLocalSize);

    if (!compute->submitAndWait())
    {
        fprintf(stderr, "OctreeBuilder: init pass failed\n");
        return false;
    }

    // ---- Ebenen 0..kMaxLevels ---------------------------------------------
    mLevels.clear();
    mLevels.push_back({0u, 1u});   // Root
    mBranchCount = 1u;

    Gpu::Buffer* order         = &mOrder[0];
    Gpu::Buffer* nextOrder     = &mOrder[1];
    Gpu::Buffer* frontier      = &mFrontier[0];
    Gpu::Buffer* nextFrontier  = &mFrontier[1];

    uint32_t nodeCount  = 1u;   // Frontier enthaelt nur den Root
    uint32_t level      = 0u;
    uint32_t levelBegin = 1u;   // Kinder des Roots beginnen bei Branch 1

    // TODO(temp): Ebenen-Permutationscheck, danach entfernen.
    /*
    Gpu::Buffer           debugOrder{};
    std::vector<uint32_t> hostOrder(atomCount, 0);

    {
        const VkDeviceSize orderBytesDebug = VkDeviceSize(atomCount) * sizeof(uint32_t);
        std::vector<uint8_t> zeros(size_t(orderBytesDebug), 0);

        factory->createBuffer
        (
            orderBytesDebug, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &debugOrder, zeros.data(), orderBytesDebug
        );
    }
    */

    /*
    // TODO(temp): Ebenen-Permutationscheck, danach entfernen.
    Gpu::Buffer           debugFrontier{};
    std::vector<uint32_t> hostFrontier(atomCount, 0);

    {
        const VkDeviceSize orderBytesDebug = VkDeviceSize(atomCount) * sizeof(uint32_t);
        std::vector<uint8_t> zeros(size_t(orderBytesDebug), 0);

        factory->createBuffer
        (
            orderBytesDebug, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &debugOrder, zeros.data(), orderBytesDebug
        );
    }
    */

    while (nodeCount > 0u)
    {
        if (level >= kMaxLevels)
        {
            fprintf
            (
                stderr,
                "OctreeBuilder: depth limit %u reached (nodeCount %u, branchAlloc %u)\n",
                kMaxLevels, nodeCount, mBranchCount
            );
            return false;
        }

        if (!compute->setStorageBuffer(*mLevelPipeline, 0, atoms.buffer) ||
            !compute->setStorageBuffer(*mLevelPipeline, 1, order->buffer) ||
            !compute->setStorageBuffer(*mLevelPipeline, 2, nextOrder->buffer) ||
            !compute->setStorageBuffer(*mLevelPipeline, 3, mBranches.buffer) ||
            !compute->setStorageBuffer(*mLevelPipeline, 4, frontier->buffer) ||
            !compute->setStorageBuffer(*mLevelPipeline, 5, nextFrontier->buffer) ||
            !compute->setStorageBuffer(*mLevelPipeline, 6, mCounters.buffer))
        {
            fprintf(stderr, "OctreeBuilder: could not bind the level buffers\n");
            return false;
        }

        const OctreeLevelPush levelPush{nodeCount, level};

        // Der Scatter schreibt nur die Ranges der Knoten dieser Ebene. Atome,
        // die in Blattoctanten der Vorebene liegen, gehoeren zu keinem Knoten
        // und wuerden sonst ihren Wert aus der uebernaechsten Ebene behalten
        // (Ping-Pong). Deshalb vorher die komplette Permutation kopieren.
        if (!factory->copyBuffer
        (
            order->buffer, nextOrder->buffer, orderBytes,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
            queue, queueIndex
        ))
        {
            fprintf(stderr, "OctreeBuilder: could not copy the order buffer\n");
            return false;
        }

        if (!compute->begin())
        {
            return false;
        }

        // Jede Ebene laeuft in einem eigenen Submit. Der Fence von
        // submitAndWait() garantiert die Ausfuehrungsreihenfolge; die
        // Speichersichtbarkeit der im vorherigen Submit geschriebenen Buffer
        // (order, frontier, branches) stellt diese Barriere her.
        compute->computeBarrier();

        compute->bind(*mLevelPipeline);
        compute->push(&levelPush, sizeof(levelPush));

        // Eine Workgroup pro Branch. Die Frontier-Kapazitaet wird nicht
        // dispatcht; nodeCount ist die tatsaechliche Knotenzahl.
        compute->dispatch(nodeCount);

        if (!compute->submitAndWait())
        {
            fprintf(stderr, "OctreeBuilder: level %u failed\n", level);
            return false;
        }

        /*
        // TODO(temp): Permutation der gerade geschriebenen Ebene pruefen.
        if (debugOrder.buffer != VK_NULL_HANDLE &&
            factory->copyBuffer
            (
                nextOrder->buffer, debugOrder.buffer,
                VkDeviceSize(atomCount) * sizeof(uint32_t),
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT,
                mEngine->computeQueue(), mEngine->computeQueueFamilyIndex()
            ))
        {
            std::memcpy(hostOrder.data(), debugOrder.mappedMemory, size_t(atomCount) * sizeof(uint32_t));

            std::vector<uint8_t> seen(atomCount, 0);
            uint32_t dups    = 0;
            uint32_t missing = 0;

            for (uint32_t i = 0; i < atomCount; ++i)
            {
                const uint32_t id = hostOrder[i];

                if (id >= atomCount || seen[id] != 0) ++dups;
                else seen[id] = 1;
            }

            for (uint32_t i = 0; i < atomCount; ++i)
            {
                if (seen[i] == 0) ++missing;
            }

            if (dups != 0 || missing != 0)
            {
                fprintf
                (
                    stderr, "OctreeBuilder: level %u order broken (dups %u, missing %u)\n",
                    level, dups, missing
                );

                for (uint32_t i = 0; i < atomCount && dups != 0; ++i)
                {
                    // erste doppelte Position ausgeben
                    const uint32_t id = hostOrder[i];

                    for (uint32_t j = 0; j < i; ++j)
                    {
                        if (hostOrder[j] == id)
                        {
                            fprintf
                            (
                                stderr, "  dup at %u value %u (first at %u)\n",
                                i, id, j
                            );
                            dups = 0;
                            break;
                        }
                    }
                }
            }
        }
        */

        /*
        // TODO(temp): Frontier-Abdeckung pruefen.
        if (debugFrontier.buffer != VK_NULL_HANDLE && nodeCount > 0u)
        {
            const VkDeviceSize frontierBytes = VkDeviceSize(nodeCount) * sizeof(Node);

            if (factory->copyBuffer
            (
                frontier->buffer, debugFrontier.buffer, frontierBytes,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT,
                VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT,
                mEngine->computeQueue(), mEngine->computeQueueFamilyIndex()
            ))
            {
                const auto* nodes = static_cast<const Node*>(debugFrontier.mappedMemory);

                std::vector<uint8_t> cover(atomCount, 0);
                uint32_t overlaps = 0;
                uint32_t badRange = 0;
                uint64_t total    = 0;

                for (uint32_t n = 0; n < nodeCount; ++n)
                {
                    const Node& node = nodes[n];

                    if (node.end < node.begin || node.end > atomCount)
                    {
                        ++badRange;
                        continue;
                    }

                    total += node.end - node.begin;

                    for (uint32_t i = node.begin; i < node.end; ++i)
                    {
                        if (cover[i] != 0) ++overlaps;
                        cover[i] = 1;
                    }
                }

                uint32_t gaps = 0;

                for (uint32_t i = 0; i < atomCount; ++i)
                {
                    if (cover[i] == 0) ++gaps;
                }

                if (overlaps != 0 || gaps != 0 || badRange != 0)
                {
                    fprintf
                    (
                        stderr,
                        "OctreeBuilder: level %u frontier broken (nodes %u, sum %llu, overlaps %u, gaps %u, bad %u)\n",
                        level, nodeCount, (unsigned long long)total, overlaps, gaps, badRange
                    );
                }
            }
        }
        */

        Counters counters{};

        if (!readCounters(counters))
        {
            fprintf(stderr, "OctreeBuilder: could not read the counters\n");
            return false;
        }

        std::swap(order, nextOrder);
        std::swap(frontier, nextFrontier);

        mBranchCount = counters.branchAlloc;

        const uint32_t nextCount = counters.nextCount[level];

        if (nextCount == 0u)
        {
            break;
        }

        mLevels.push_back({levelBegin, mBranchCount});
        levelBegin = mBranchCount;
        nodeCount  = nextCount;
        ++level;
    }

    mOrderCurrent = order;

    // TODO(temp): Debug-Buffer freigeben.
    //factory->destroyBuffer(&debugOrder);
    //factory->destroyBuffer(&debugFrontier);

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
