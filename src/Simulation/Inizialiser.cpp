#include "Inizialiser.h"
#include "Math/Math.h"
#include "Simulation/Structures.h"
#include "Gpu/BufferFactory.h"
#include "Gpu/ComputeContext.h"
#include "Gpu/Pipeline/ComputePipeline.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/VulkanEngine.h"

#include <atomic>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vulkan/vulkan_core.h>

namespace { //----------------------------------------------------------------------------------------------------------

// Parameter des Oktrees. Sie gelten fuer den CPU-Referenzsort und fuer den
// GPU-Sort gleichermassen; die Shader bekommen maxDepth/maxAtomsPerLeaf als
// Push-Constants, damit es nur eine Quelle der Wahrheit gibt.
constexpr uint32_t kMaxAtomsPerLeaf = 1;
constexpr uint32_t kMaxDepth        = 21;

// Muss zu LOCAL_SIZE in octreeInit.comp, octreeLevel.comp und
// octreePermute.comp passen.
constexpr uint32_t kLocalSize = 64;

unsigned getOctant(const Math::vec3& vec, const Math::vec3& center = Math::vec3{0})
{
    return  (vec.x >= center.x)      |
            (vec.y >= center.y) << 1 |
            (vec.z >= center.z) << 2 ;
}
//----------------------------------------------------------------------------------------------------------------------

// Knoten der aktuellen Oktree-Ebene. Das Layout muss exakt zu NodeData in
// octreeInit.comp und octreeLevel.comp passen (alle Mitglieder Skalare,
// deshalb dicht gepackt).
struct OctreeNode
{
    uint32_t branch;
    uint32_t begin;
    uint32_t end;
    uint32_t depth;
    float    minX;
    float    minY;
    float    minZ;
    float    sizeX;
    float    sizeY;
    float    sizeZ;
};
static_assert(sizeof(OctreeNode) == 40, "OctreeNode must match NodeData in octreeLevel.comp");

// Globale Zaehler des GPU-Sorts. Layout wie Counters in den Shadern.
struct OctreeCounters
{
    uint32_t branchAlloc;
    uint32_t levelCount;
    uint32_t nextCount;
    uint32_t pad;
};
static_assert(sizeof(OctreeCounters) == 16, "OctreeCounters must match Counters in the octree shaders");

// Push-Constant-Bloecke. Alle Mitglieder sind Skalare, damit die Groessen
// unabhaengig von vec3-Alignment sind.
struct OctreeInitPush
{
    float    rootMinX;
    float    rootMinY;
    float    rootMinZ;
    float    boxX;
    float    boxY;
    float    boxZ;
    uint32_t count;
};
static_assert(sizeof(OctreeInitPush) == 28, "OctreeInitPush must match octreeInit.comp");

struct OctreeLevelPush
{
    uint32_t maxDepth;
    uint32_t maxAtomsPerLeaf;
    uint32_t branchCapacity;
    uint32_t frontierCapacity;
};
static_assert(sizeof(OctreeLevelPush) == 16, "OctreeLevelPush must match octreeLevel.comp");

struct OctreePermutePush
{
    uint32_t count;
};
static_assert(sizeof(OctreePermutePush) == 4, "OctreePermutePush must match octreePermute.comp");

} // namespace ---------------------------------------------------------------------------------------------------------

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

void Initializer::sortAtoms()
{
    if (mAtoms.empty())
    {
        return;
    }

    // Ein Blatt enthaelt genau ein Atom; maxDepth ist nur ein Schutz gegen
    // Endlos-Rekursion, wenn zwei Atome exakt dieselbe Position haben.
    // kMaxAtomsPerLeaf und kMaxDepth stehen im anonymen Namespace, weil der
    // GPU-Sort dieselben Werte benutzt.

    // Die Atome liegen in einer Box um den Ursprung. BoxOffset ist die
    // minimale Ecke, nicht die Kantenlaenge.
    const Math::vec3 box     = mParameter->box.load(std::memory_order_relaxed);
    const Math::vec3 rootMin = box * -0.5f;

    // Phase 1: nur Indizes. order[i] ist der Atomindex, der nach dem Sortieren
    // an Position i steht. Der Vektor wird levelweise umsortiert; mAtoms bleibt
    // bis zum Schluss unveraendert.
    std::vector<uint32_t> order(mAtoms.size());

    for (uint32_t i = 0; i < uint32_t(order.size()); ++i)
    {
        order[i] = i;
    }

    mBranches.clear();
    mBranches.reserve(mAtoms.size() * 2);
    mBranches.push_back(Branch{});
    mBranches[0].BoxOffset   = rootMin;
    mBranches[0].atomsOffset = 0;
    mBranches[0].parent      = 0;

    // Ein Knoten der aktuellen Ebene. begin/end beschreiben den Bereich in
    // order, min/size die zugehoerige Box.
    struct Node
    {
        uint32_t   branch;
        uint32_t   begin;
        uint32_t   end;
        Math::vec3 min;
        Math::vec3 size;
        uint32_t   depth;
    };

    std::vector<Node>     level;
    std::vector<Node>     nextLevel;
    std::vector<uint32_t> scratch;

    level.push_back({0, 0, uint32_t(order.size()), rootMin, box, 0});

    // Breitensuche: Alle Kinder einer Ebene werden hintereinander angehaengt.
    // Dadurch liegen die Kinder eines Branches zusammen, und branchesOffset +
    // Summe von branchSize[0..o-1] ergibt den Kindindex fuer Oktant o.
    while (!level.empty())
    {
        nextLevel.clear();
        nextLevel.reserve(level.size() * 8);

        for (const Node& node : level)
        {
            const Math::vec3 center = node.min + node.size * 0.5f;
            const Math::vec3 half   = node.size * 0.5f;

            // 1. Atome auf die acht Unteroktanten aufteilen (zaehlen).
            uint32_t counts[8] = {};

            for (uint32_t i = node.begin; i < node.end; ++i)
            {
                const Math::vec3& position = mAtoms[order[i]].pos;

                // Kontrolle: Die Range eines Knotens darf nur Atome enthalten,
                // die wirklich in seiner Box liegen.
                assert(position.x >= node.min.x - 1e-3f && position.x <= node.min.x + node.size.x + 1e-3f);
                assert(position.y >= node.min.y - 1e-3f && position.y <= node.min.y + node.size.y + 1e-3f);
                assert(position.z >= node.min.z - 1e-3f && position.z <= node.min.z + node.size.z + 1e-3f);

                const uint32_t o = getOctant(position, center);
                ++counts[o];
            }

            // 2. Praefixsummen: offsets[o] ist der Start von Oktant o in order.
            uint32_t offsets[9] = {};
            offsets[0] = node.begin;

            for (uint32_t o = 0; o < 8; ++o)
            {
                mBranches[node.branch].atomsSize[o] = counts[o];
                offsets[o + 1] = offsets[o] + counts[o];
            }

            // 3. Counting-Sort in order: stabil und ohne Atomkopie.
            scratch.resize(node.end - node.begin);

            uint32_t write[8] = {};

            for (uint32_t o = 0; o < 8; ++o)
            {
                write[o] = offsets[o] - node.begin;
            }

            for (uint32_t i = node.begin; i < node.end; ++i)
            {
                const uint32_t index = order[i];
                const uint32_t o     = getOctant(mAtoms[index].pos, center);

                // Vorerst nur der Oktant im jeweiligen Elternknoten. Der
                // Branch-Index kommt spaeter dazu, wenn der Baum an die GPU geht.
                mAtoms[index].parent = o;
                scratch[write[o]++] = index;
            }

            std::copy(scratch.begin(), scratch.end(), order.begin() + node.begin);

            // 4. Kinder anlegen. Ein Oktant mit einem Atom ist bereits ein
            // Blatt und bekommt keinen eigenen Branch.
            const uint32_t firstChild = uint32_t(mBranches.size());
            uint32_t       childCount = 0;

            for (uint32_t o = 0; o < 8; ++o)
            {
                const bool subdivide =
                    (counts[o] > kMaxAtomsPerLeaf) &&
                    (node.depth < kMaxDepth);

                mBranches[node.branch].branchSize[o] = subdivide ? 1u : 0u;

                if (!subdivide)
                {
                    continue;
                }

                Math::vec3 childMin = node.min;

                if (o & 1u) childMin.x += half.x;
                if (o & 2u) childMin.y += half.y;
                if (o & 4u) childMin.z += half.z;

                const uint32_t childBranch = uint32_t(mBranches.size());
                mBranches.push_back(Branch{});
                mBranches[childBranch].BoxOffset   = childMin;
                mBranches[childBranch].atomsOffset = offsets[o];
                mBranches[childBranch].parent      = node.branch;

                nextLevel.push_back
                (
                    {childBranch, offsets[o], offsets[o + 1], childMin, half, node.depth + 1}
                );

                ++childCount;
            }

            mBranches[node.branch].branchesOffset = (childCount > 0) ? firstChild : 0;
        }

        level.swap(nextLevel);
    }

    // Kontrolle: order muss eine Permutation aller Atomindizes sein, und jede
    // Branch-Range muss im Atomarray liegen.
    {
        std::vector<uint8_t> seen(mAtoms.size(), 0);

        for (uint32_t index : order)
        {
            assert(index < mAtoms.size());
            assert(seen[index] == 0);
            seen[index] = 1;
        }

        for (const Branch& branch : mBranches)
        {
            uint32_t atomCount = 0;

            for (uint32_t o = 0; o < 8; ++o)
            {
                atomCount += branch.atomsSize[o];
            }

            assert(branch.atomsOffset + atomCount <= mAtoms.size());
        }
    }

    // Phase 2: Jetzt ist die endgueltige Reihenfolge bekannt und wird in einem
    // Rutsch umkopiert. Die Branch-Offsets zeigen danach auf dieselben
    // Positionen in mAtoms.
    Atoms sorted;
    sorted.reserve(mAtoms.size());

    for (uint32_t index : order)
    {
        sorted.push_back(mAtoms[index]);
    }

    mAtoms.swap(sorted);

    printf
    (
        "Initializer: sorted %zu atoms into %zu octree branches\n",
        mAtoms.size(),
        mBranches.size()
    );
}
//----------------------------------------------------------------------------------------------------------------------

Initializer::GpuAtoms Initializer::sortAtomsOnGpu(const Gpu::Buffer& atoms)
{
    using namespace Math;

    GpuAtoms branches;

    if (mEngine == nullptr || mParameter == nullptr || !mEngine->hasComputeQueue())
    {
        fprintf(stderr, "Initializer: no compute queue for the GPU octree sort\n");
        return branches;
    }

    Gpu::ComputeContext*          compute   = mEngine->computeContext();
    Gpu::BufferFactory*           factory   = mEngine->bufferFactory();
    Gpu::Pipeline::PipelineFactory* pipelines = mEngine->pipelineFactory();

    if (compute == nullptr || !compute->isValid() || factory == nullptr || pipelines == nullptr)
    {
        fprintf(stderr, "Initializer: compute context, buffer factory or pipeline factory is missing\n");
        return branches;
    }

    const uint32_t atomCount = uint32_t(mAtoms.size());

    if (atomCount == 0 || atoms.buffer == VK_NULL_HANDLE)
    {
        fprintf(stderr, "Initializer: atom buffer is empty\n");
        return branches;
    }

    // Pro Ebene gibt es hoechstens atomCount/2 Branches: Jeder Branch ausser
    // der Wurzel enthaelt mindestens zwei Atome, und die Ranges einer Ebene
    // sind disjunkt. Die zusaetzlichen Plaetze sind Reserve fuer die Wurzel.
    const uint32_t frontierCapacity = atomCount / 2 + 2;

    // Ueber alle Ebenen: hoechstens atomCount/2 Branches pro Tiefe plus die
    // Wurzel. Der Faktor (kMaxDepth + 1) deckt die Tiefen 0..kMaxDepth ab;
    // die zusaetzliche Eins ist Sicherheitsreserve fuer den Notfall.
    const uint32_t branchCapacity = 1 + (kMaxDepth + 1) * (atomCount / 2 + 1);

    Gpu::Buffer order{};
    Gpu::Buffer scratch{};
    Gpu::Buffer frontierA{};
    Gpu::Buffer frontierB{};
    Gpu::Buffer counters{};
    Gpu::Buffer sortedAtoms{};

    const VkBufferUsageFlags storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;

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

    auto releaseTemporaries = [factory, &order, &scratch, &frontierA, &frontierB, &counters, &sortedAtoms]()
    {
        factory->destroyBuffer(&order);
        factory->destroyBuffer(&scratch);
        factory->destroyBuffer(&frontierA);
        factory->destroyBuffer(&frontierB);
        factory->destroyBuffer(&counters);
        factory->destroyBuffer(&sortedAtoms);
    };

    const bool buffersCreated =
        create(VkDeviceSize(atomCount) * sizeof(uint32_t), storage | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &order) &&
        create(VkDeviceSize(atomCount) * sizeof(uint32_t), storage, &scratch) &&
        create(VkDeviceSize(frontierCapacity) * sizeof(OctreeNode), storage, &frontierA) &&
        create(VkDeviceSize(frontierCapacity) * sizeof(OctreeNode), storage, &frontierB) &&
        create(sizeof(OctreeCounters), storage | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &counters) &&
        create(VkDeviceSize(branchCapacity) * sizeof(Branch), storage | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &branches) &&
        create
        (
            VkDeviceSize(atomCount) * sizeof(Atom),
            storage | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            &sortedAtoms
        );

    if (!buffersCreated)
    {
        fprintf(stderr, "Initializer: could not create the GPU octree buffers\n");
        releaseTemporaries();
        factory->destroyBuffer(&branches);
        return GpuAtoms{};
    }

    // Alle vier Passes laufen auf der Compute-Queue. Der Host gibt nur
    // Dispatches und Barrieren aus; keine Bufferinhalte werden gelesen.
    auto fail = [&](const char* message) -> GpuAtoms
    {
        fprintf(stderr, "Initializer: %s\n", message);
        releaseTemporaries();
        factory->destroyBuffer(&branches);
        return GpuAtoms{};
    };

    auto makeBinding = [](uint32_t binding)
    {
        VkDescriptorSetLayoutBinding result = {};
        result.binding         = binding;
        result.descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        result.descriptorCount = 1;
        result.stageFlags      = VK_SHADER_STAGE_COMPUTE_BIT;
        return result;
    };

    const std::string& shaderDir = mEngine->renderShaderDir();

    VkDescriptorSetLayoutBinding initBindings[4];
    VkDescriptorSetLayoutBinding levelBindings[7];
    VkDescriptorSetLayoutBinding advanceBindings[1];
    VkDescriptorSetLayoutBinding permuteBindings[3];

    for (uint32_t i = 0; i < 4; ++i) initBindings[i] = makeBinding(i);
    for (uint32_t i = 0; i < 7; ++i) levelBindings[i] = makeBinding(i);
    for (uint32_t i = 0; i < 1; ++i) advanceBindings[i] = makeBinding(i);
    for (uint32_t i = 0; i < 3; ++i) permuteBindings[i] = makeBinding(i);

    auto initPipeline = pipelines->createComputePipeline
    (
        shaderDir + "octreeInit.comp.spv",
        initBindings,
        4,
        sizeof(OctreeInitPush)
    );

    auto levelPipeline = pipelines->createComputePipeline
    (
        shaderDir + "octreeLevel.comp.spv",
        levelBindings,
        7,
        sizeof(OctreeLevelPush)
    );

    auto advancePipeline = pipelines->createComputePipeline
    (
        shaderDir + "octreeAdvance.comp.spv",
        advanceBindings,
        1,
        0
    );

    auto permutePipeline = pipelines->createComputePipeline
    (
        shaderDir + "octreePermute.comp.spv",
        permuteBindings,
        3,
        sizeof(OctreePermutePush)
    );

    if (!initPipeline || !levelPipeline || !advancePipeline || !permutePipeline)
    {
        return fail("could not create the GPU octree pipelines");
    }

    // ---- Pass 0: Wurzel, Identitaetspermutation und Zaehler ----------------
    if (!compute->setStorageBuffer(*initPipeline, 0, order.buffer) ||
        !compute->setStorageBuffer(*initPipeline, 1, branches.buffer) ||
        !compute->setStorageBuffer(*initPipeline, 2, frontierA.buffer) ||
        !compute->setStorageBuffer(*initPipeline, 3, counters.buffer))
    {
        return fail("could not bind the octree init buffers");
    }

    const vec3 box     = mParameter->box.load(std::memory_order_relaxed);
    const vec3 rootMin = box * -0.5f;

    const OctreeInitPush initPush
    {
        rootMin.x, rootMin.y, rootMin.z,
        box.x, box.y, box.z,
        atomCount
    };

    if (!compute->begin())
    {
        return fail("could not begin the octree init pass");
    }

    compute->bind(*initPipeline);
    compute->push(&initPush, sizeof(initPush));
    compute->dispatch((atomCount + kLocalSize - 1) / kLocalSize);
    compute->computeBarrier();

    if (!compute->submitAndWait())
    {
        return fail("octree init pass failed");
    }

    // ---- Ebenen 0..kMaxDepth: zaehlen, sortieren, Kinder anlegen -----------
    Gpu::Buffer* current = &frontierA;
    Gpu::Buffer* next    = &frontierB;

    const OctreeLevelPush levelPush
    {
        kMaxDepth,
        kMaxAtomsPerLeaf,
        branchCapacity,
        frontierCapacity
    };

    // Ein Workgroup-Aufruf verarbeitet genau einen Knoten. Die Dispatch-
    // Gruppenzahl ist deshalb die Frontier-Kapazitaet, nicht die Kapazitaet
    // geteilt durch die Workgroup-Groesse.
    const uint32_t levelGroups = frontierCapacity;

    // Auch leere Ebenen werden dispatcht: Der Level-Pass liest levelCount aus
    // dem GPU-Buffer und kehrt sofort zurueck. Dadurch braucht der Host
    // keinen Readback, um die Tiefe des Baumes zu erfahren.
    for (uint32_t level = 0; level <= kMaxDepth; ++level)
    {
        if (!compute->setStorageBuffer(*levelPipeline, 0, atoms.buffer) ||
            !compute->setStorageBuffer(*levelPipeline, 1, order.buffer) ||
            !compute->setStorageBuffer(*levelPipeline, 2, scratch.buffer) ||
            !compute->setStorageBuffer(*levelPipeline, 3, branches.buffer) ||
            !compute->setStorageBuffer(*levelPipeline, 4, current->buffer) ||
            !compute->setStorageBuffer(*levelPipeline, 5, next->buffer) ||
            !compute->setStorageBuffer(*levelPipeline, 6, counters.buffer))
        {
            return fail("could not bind the octree level buffers");
        }

        if (!compute->begin())
        {
            return fail("could not begin the octree level pass");
        }

        compute->bind(*levelPipeline);
        compute->push(&levelPush, sizeof(levelPush));
        compute->dispatch(levelGroups);
        compute->computeBarrier();

        if (!compute->submitAndWait())
        {
            return fail("octree level pass failed");
        }

        // nextCount -> levelCount, nextCount = 0.
        if (!compute->setStorageBuffer(*advancePipeline, 0, counters.buffer))
        {
            return fail("could not bind the octree counter buffer");
        }

        if (!compute->begin())
        {
            return fail("could not begin the octree advance pass");
        }

        compute->bind(*advancePipeline);
        compute->dispatch(1);
        compute->computeBarrier();

        if (!compute->submitAndWait())
        {
            return fail("octree advance pass failed");
        }

        std::swap(current, next);
    }

    // TEMPORAERE KONTROLLE (wird nach dem Test wieder entfernt): dieselben
    // Positionen mit dem CPU-Referenzsort bearbeiten.
    sortAtoms();
    printf("Initializer: DEBUG CPU branches=%zu\n", mBranches.size());

    // TEMPORAERE KONTROLLE (wird nach dem Test wieder entfernt): Branch-
    // Anzahl einmalig auf den Host kopieren.
    {
        Gpu::Buffer debugCounters{};

        if (factory->createBuffer
        (
            sizeof(OctreeCounters),
            VK_BUFFER_USAGE_TRANSFER_DST_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &debugCounters
        ))
        {
            factory->copyBuffer
            (
                counters.buffer,
                debugCounters.buffer,
                sizeof(OctreeCounters),
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                VK_ACCESS_SHADER_WRITE_BIT,
                VK_PIPELINE_STAGE_HOST_BIT,
                VK_ACCESS_HOST_READ_BIT,
                mEngine->computeQueue(),
                mEngine->computeQueueFamilyIndex()
            );

            void* mapped = nullptr;

            if (vkMapMemory(mEngine->device(), debugCounters.memory, 0, sizeof(OctreeCounters), 0, &mapped) == VK_SUCCESS)
            {
                const OctreeCounters result = *static_cast<const OctreeCounters*>(mapped);
                vkUnmapMemory(mEngine->device(), debugCounters.memory);

                printf
                (
                    "Initializer: DEBUG GPU branchAlloc=%u levelCount=%u nextCount=%u\n",
                    result.branchAlloc,
                    result.levelCount,
                    result.nextCount
                );
            }

            factory->destroyBuffer(&debugCounters);
        }
    }

    // ---- Letzter Pass: Atome in die endgueltige Reihenfolge bringen --------
    if (!compute->setStorageBuffer(*permutePipeline, 0, atoms.buffer) ||
        !compute->setStorageBuffer(*permutePipeline, 1, order.buffer) ||
        !compute->setStorageBuffer(*permutePipeline, 2, sortedAtoms.buffer))
    {
        return fail("could not bind the octree permutation buffers");
    }

    const OctreePermutePush permutePush{atomCount};

    if (!compute->begin())
    {
        return fail("could not begin the octree permutation pass");
    }

    compute->bind(*permutePipeline);
    compute->push(&permutePush, sizeof(permutePush));
    compute->dispatch((atomCount + kLocalSize - 1) / kLocalSize);
    compute->computeBarrier();

    if (!compute->submitAndWait())
    {
        return fail("octree permutation pass failed");
    }

    // Die sortierten Atome zurueck in den urspruenglichen Buffer kopieren.
    // Der Handle bleibt damit stabil; der Umweg ueber sortedAtoms ist noetig,
    // weil eine Permutation nicht parallel in-place geschrieben werden kann.
    if (!factory->copyBuffer
    (
        sortedAtoms.buffer,
        atoms.buffer,
        VkDeviceSize(atomCount) * sizeof(Atom),
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_ACCESS_SHADER_WRITE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
        mEngine->computeQueue(),
        mEngine->computeQueueFamilyIndex()
    ))
    {
        return fail("could not copy the sorted atoms back");
    }

    releaseTemporaries();

    // Die exakte Branch-Anzahl liegt nur auf der GPU. Ein Readback waere
    // genau das, was der GPU-Sort vermeiden soll; deshalb wird hier die
    // Kapazitaet geloggt, nicht die belegte Anzahl.
    printf
    (
        "Initializer: GPU octree sort finished for %u atoms "
        "(branch capacity %u, frontier capacity %u)\n",
        atomCount,
        branchCapacity,
        frontierCapacity
    );

    return branches;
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
   