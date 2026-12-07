#include "InputOutputManager.h"

#include "Gpu/Buffer.h" // IWYU pragma: keep
#include "Gpu/ComputeContext.h"
#include "Gpu/Pipeline/ComputePipeline.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/VulkanEngine.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <glm/geometric.hpp>
#include <iomanip>
#include <locale>
#include <system_error>
#include <utility>

using namespace Simulation;

namespace {

// Beschreibt ein Storage-Buffer-Binding fuer den updateInstances-Shader.
VkDescriptorSetLayoutBinding makeInstancesBinding(uint32_t binding)
{
    VkDescriptorSetLayoutBinding result = {};

    result.binding         = binding;
    result.descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    result.descriptorCount = 1;
    result.stageFlags      = VK_SHADER_STAGE_COMPUTE_BIT;

    return result;
}
//----------------------------------------------------------------------------------------------------------------------

// Ersetzt ein fuehrendes "~/" bzw. "~" durch $HOME. std::filesystem macht das
// nicht selbst, und ein literal angelegtes "~"-Verzeichnis waere unangenehm.
std::string expandHome(const std::string& path)
{
    if (path.empty() || path.front() != '~')
    {
        return path;
    }

    const char* home = std::getenv("HOME");

    if (home == nullptr)
    {
        return path;
    }

    if (path.size() == 1)
    {
        return home;
    }

    if (path[1] == '/')
    {
        return std::string(home) + path.substr(1);
    }

    return path;
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace

InputOutputManager::InputOutputManager(Parameter* parameter, Gpu::VulkanEngine* engine)
    : mParameter(parameter)
    , mCompute((engine != nullptr) ? engine->computeContext() : nullptr)
    , mRandom(std::random_device{}())
{
    assert(parameter != nullptr);
    assert(engine != nullptr && mCompute != nullptr);

    // Die Veroeffentlichung der Instanzen gehoert zum Ausgabepfad; die
    // Pipeline wird deshalb hier statt im Simulator angelegt.
    VkDescriptorSetLayoutBinding bindings[2];
    for (uint32_t i = 0; i < 2; ++i) bindings[i] = makeInstancesBinding(i);

    mUpdateInstancesPipeline = engine->pipelineFactory()->createComputePipeline
    (
        engine->renderShaderDir() + "updateInstances.comp.spv",
        bindings,
        2,
        sizeof(float) * 4
    );

    assert(mUpdateInstancesPipeline != nullptr);
}
//----------------------------------------------------------------------------------------------------------------------

InputOutputManager::~InputOutputManager()
{
    stop();
}
//----------------------------------------------------------------------------------------------------------------------

void InputOutputManager::start()
{
    if (mThread.joinable())
    {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(mMutex);
        mStop = false;
    }

    mThread = std::thread(&InputOutputManager::run, this);
}
//----------------------------------------------------------------------------------------------------------------------

void InputOutputManager::stop()
{
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mStop = true;
    }

    mWake.notify_all();

    if (mThread.joinable())
    {
        mThread.join();
    }
}
//----------------------------------------------------------------------------------------------------------------------

bool InputOutputManager::readAtoms(CpuAtoms& atoms, Math::vec3& box)
{
    if (mParameter == nullptr)
    {
        return false;
    }

    return readAtoms(mParameter->inputFileName, atoms, box);
}
//----------------------------------------------------------------------------------------------------------------------

bool InputOutputManager::readAtoms(const std::string& path, CpuAtoms& atoms, Math::vec3& box)
{
    if (path.empty())
    {
        return false;
    }

    const std::string file = expandHome(path);
    std::ifstream in(file, std::ios::binary);

    if (!in)
    {
        fprintf(stderr, "InputOutputManager: could not open input file '%s'\n", file.c_str());
        return false;
    }

    // Klassische Locale: Dezimalpunkt statt Komma, unabhaengig von der
    // Systemeinstellung.
    in.imbue(std::locale::classic());

    uint32_t atomCount = 0;
    std::string boxLabel;
    float bx = 0.f;
    float by = 0.f;
    float bz = 0.f;

    in >> atomCount >> boxLabel >> bx >> by >> bz;

    if (!in || atomCount == 0u)
    {
        fprintf(stderr, "InputOutputManager: invalid header in '%s'\n", file.c_str());
        return false;
    }

    CpuAtoms loaded(atomCount);

    for (uint32_t i = 0u; i < atomCount; ++i)
    {
        std::string tag;
        float px = 0.f;
        float py = 0.f;
        float pz = 0.f;
        float vx = 0.f;
        float vy = 0.f;
        float vz = 0.f;

        in >> tag >> px >> py >> pz >> vx >> vy >> vz;

        if (!in)
        {
            fprintf(stderr, "InputOutputManager: truncated input file '%s' at atom %u\n",
                    file.c_str(), i);
            return false;
        }

        Atom& atom = loaded[i];
        atom.pos  = Math::vec3{px, py, pz};
        atom.vel  = Math::vec3{vx, vy, vz};
        atom.mass = 1.f;
    }

    box   = Math::vec3{bx, by, bz};
    atoms = std::move(loaded);

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

void InputOutputManager::genNormalDistribution(CpuAtoms& atoms)
{
    using namespace Math;

    const auto  nAtoms     = mParameter->nAtoms.load(std::memory_order_relaxed);
    const auto  freelength = mParameter->freelength.load(std::memory_order_relaxed);
    const float boxDim     = cbrt(1.f * nAtoms) * freelength;
    const auto  box        = vec3(boxDim, boxDim, boxDim);
    const float rStandard  = 0.25f;
    const float rMax2      = boxDim * boxDim * rStandard * rStandard;
    const float angularMomentum = mParameter->angularMomentum.load(std::memory_order_relaxed);

    mParameter->box.store(box, std::memory_order_relaxed);
    atoms.clear();
    atoms.resize(nAtoms);

    // Die Verteilungen einmal anlegen statt pro Atom und Versuch.
    std::normal_distribution<float> distZ(0.f, box.z * rStandard);

    std::uniform_real_distribution<float> distX(-box.x * rStandard, box.x * rStandard);
    std::uniform_real_distribution<float> distY(-box.y * rStandard, box.y * rStandard);

    // mRandom ist nicht threadsicher, deshalb bleibt die Erzeugung seriell.
    for (int i = 0; i < int(nAtoms); ++i)
    {
        while (true)
        {
            const vec3 p{distX(mRandom), distY(mRandom), distZ(mRandom) * 1e-2f};
            const float r2 = dot(p, p);

            if (r2 < rMax2)
            {
                atoms[i].pos  = p;
                atoms[i].mass = 1.0f;
                atoms[i].vel  = -glm::cross(p, {0.f, 0.f, 1.f}) * angularMomentum;

                break;
            }
        }
    }

    printf("Atoms ready!\n");
}
//----------------------------------------------------------------------------------------------------------------------

bool InputOutputManager::updateInstances
(
    const Buffer&     atoms,
    Buffer&           instances,
    uint32_t          atomCount,
    const Math::vec3& box
)
{
    if (mParameter->isOutPutReady.load(std::memory_order_relaxed))
    {
        return true;
    }

    if (mCompute == nullptr || mUpdateInstancesPipeline == nullptr)
    {
        return false;
    }

    const struct Push
    {
        uint32_t atomCount;
        float    bx;
        float    by;
        float    bz;
    } push
    {
        atomCount,
        box.x,
        box.y,
        box.z
    };

    bool isOutPutReady = mCompute->setStorageBuffer(*mUpdateInstancesPipeline, 0, atoms.buffer) &&
                         mCompute->setStorageBuffer(*mUpdateInstancesPipeline, 1, instances.buffer);

    if (!isOutPutReady) return false;

    isOutPutReady = mCompute->begin();
    if (!isOutPutReady) return false;

    mCompute->bind(*mUpdateInstancesPipeline);
    mCompute->push(&push, sizeof(Push));
    mCompute->dispatch((push.atomCount + WorkGroubSize - 1u) / WorkGroubSize);

    isOutPutReady = mCompute->submitAndWait();

    mParameter->isOutPutReady.store(isOutPutReady, std::memory_order_release);

    return isOutPutReady;
}
//----------------------------------------------------------------------------------------------------------------------

bool InputOutputManager::writeSnapshot(uint32_t step, CpuAtoms&& atoms, const Math::vec3& box)
{
    std::lock_guard<std::mutex> lock(mMutex);

    if (!mThread.joinable() || mStop || mPending != nullptr)
    {
        return false;
    }

    mPending         = std::make_unique<Snapshot>();
    mPending->step   = step;
    mPending->atoms  = std::move(atoms);
    mPending->box    = box;

    mWake.notify_one();

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

bool InputOutputManager::idle() const
{
    std::lock_guard<std::mutex> lock(mMutex);

    return mPending == nullptr;
}
//----------------------------------------------------------------------------------------------------------------------

void InputOutputManager::run()
{
    std::unique_lock<std::mutex> lock(mMutex);

    while (true)
    {
        mWake.wait(lock, [this]() { return mStop || mPending != nullptr; });

        // Beim Stoppen wird ein bereits anstehender Snapshot noch geschrieben;
        // erst wenn die Warteschlange leer ist, endet der Thread.
        if (mPending == nullptr)
        {
            break;
        }

        std::unique_ptr<Snapshot> snapshot = std::move(mPending);
        mPending.reset();

        lock.unlock();
        writeFile(*snapshot);
        lock.lock();
    }
}
//----------------------------------------------------------------------------------------------------------------------

bool InputOutputManager::saveAtoms(const std::string& path, const CpuAtoms& atoms, const Math::vec3& box) const
{
    const std::string file = expandHome(path);

    std::error_code ec;
    const std::filesystem::path filePath(file);

    if (filePath.has_parent_path())
    {
        std::filesystem::create_directories(filePath.parent_path(), ec);

        if (ec)
        {
            fprintf(stderr, "InputOutputManager: could not create '%s': %s\n",
                    filePath.parent_path().string().c_str(), ec.message().c_str());
            return false;
        }
    }

    std::ofstream out(file, std::ios::binary | std::ios::trunc);

    if (!out)
    {
        fprintf(stderr, "InputOutputManager: could not open output file '%s'\n", file.c_str());
        return false;
    }

    out.imbue(std::locale::classic());
    out << atoms.size() << '\n';
    out << std::scientific << std::setprecision(7);

    out << "Box: " << box.x << ' '
                   << box.y << ' '
                   << box.z << '\n';

    for (const Atom& atom : atoms)
    {
        out << "Xx  " << atom.pos.x << ' '
                       << atom.pos.y << ' '
                       << atom.pos.z << ' '
                       << atom.vel.x << ' '
                       << atom.vel.y << ' '
                       << atom.vel.z << '\n';
    }

    return out.good();
}
//----------------------------------------------------------------------------------------------------------------------

bool InputOutputManager::writeFile(const Snapshot& snapshot) const
{
    return saveAtoms(stepPath(snapshot.step), snapshot.atoms, snapshot.box);
}
//----------------------------------------------------------------------------------------------------------------------

std::string InputOutputManager::stepPath(uint32_t step) const
{
    std::string dir  = expandHome(mParameter->outputDir);
    if (dir.empty())
    {
        dir = ".";
    }

    char name[64] = {};
    std::snprintf(name, sizeof(name), "step%010u.xyz", step);

    std::filesystem::path path(dir);
    path /= name;

    return path.string();
}
//----------------------------------------------------------------------------------------------------------------------
