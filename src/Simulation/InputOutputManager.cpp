#include "InputOutputManager.h"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <system_error>
#include <utility>

using namespace Simulation;

namespace {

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

InputOutputManager::InputOutputManager(Parameter* parameter)
    : mParameter(parameter)
{
    assert(parameter != nullptr);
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
    if (mParameter == nullptr || mParameter->inputFileName.empty())
    {
        return false;
    }

    std::ifstream in(mParameter->inputFileName, std::ios::binary);

    if (!in)
    {
        fprintf(stderr, "InputOutputManager: could not open input file '%s'\n",
                mParameter->inputFileName.c_str());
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
        fprintf(stderr, "InputOutputManager: invalid header in '%s'\n",
                mParameter->inputFileName.c_str());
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
                    mParameter->inputFileName.c_str(), i);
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

bool InputOutputManager::writeFile(const Snapshot& snapshot) const
{
    const std::string path = stepPath(snapshot.step);

    std::error_code ec;
    const std::filesystem::path filePath(path);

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

    std::ofstream out(path, std::ios::binary | std::ios::trunc);

    if (!out)
    {
        fprintf(stderr, "InputOutputManager: could not open output file '%s'\n", path.c_str());
        return false;
    }

    out.imbue(std::locale::classic());
    out << snapshot.atoms.size() << '\n';
    out << std::scientific << std::setprecision(7);

    out << "Box: " << snapshot.box.x << ' '
                   << snapshot.box.y << ' '
                   << snapshot.box.z << '\n';

    for (const Atom& atom : snapshot.atoms)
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
