#include "CpuSimulator.h"

#include "Math/Math.h"
#include "Simulation/Parameter.h"
#include "Simulation/Structures.h"
#include "Simulation/InOutPutManager.h"
#include "Simulation/TreeBuilder.h"
#include "Simulation/Averager.h"
#include "Simulation/EnerGrad.h"

#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>
#include <omp.h>


namespace { //----------------------------------------------------------------------------------------------------------

static constexpr const uint32_t OctantOffsetBitNumber = 8 * sizeof(uint32_t) - 3;
static constexpr const uint32_t OctantMask = 0b111 << OctantOffsetBitNumber;
static constexpr const uint32_t IndexMask = ~OctantMask; 
//---------------------------------------------------------------------------------------------------------------------- 

static constexpr auto numberToOctant(uint32_t data)
{
    return data << OctantOffsetBitNumber;
}
//----------------------------------------------------------------------------------------------------------------------

static constexpr auto octantToNumber(uint32_t data)
{
    return data >> OctantOffsetBitNumber;
}
//----------------------------------------------------------------------------------------------------------------------

unsigned octant(const Math::vec3& a, const Math::vec3& b)
{
    return  (a.x >= b.x)        |
            (a.y >= b.y) << 1u  |
            (a.z >= b.z) << 2u;
}
//----------------------------------------------------------------------------------------------------------------------

Math::vec3 calculatePeriodicDistance(const Math::vec3& a, const Math::vec3& b, const Math::vec3& box)
{
    Math::vec3 halfBox = box * 0.5f;
    Math::vec3 x = b - a;

    // Branchless: Wähle box.x, wenn Bedingung wahr ist, sonst 0
    if (x.x < -halfBox.x) x.x += box.x;
    if (x.y < -halfBox.y) x.y += box.y;
    if (x.z < -halfBox.z) x.z += box.z;

    if (x.x >= halfBox.x) x.x -= box.x;
    if (x.y >= halfBox.y) x.y -= box.y;
    if (x.z >= halfBox.z) x.z -= box.z;

    return x;
}
//----------------------------------------------------------------------------------------------------------------------


Math::vec4 enerGrad(const Math::vec3& x)
{
    const float r2 = dot(x,x) + 1e-10f;

    // U = 4 (1 / r^2 - 1 / r)
    // grad(U) = 4 ( -r / r^4 + r / r^3)

    float invR  = 1.f / sqrt(r2);   
    float invR3 = invR * invR * invR; 
    float invR4 = invR3 * invR;       

    float factor = (-2.f * invR4 + invR3) * 4;

    // factor 1/2 is included, because the erngery is one half at this atom and one half at the other
    float ePot   = (1.f / r2 - invR) * 2;
    
    Math::vec3 acc = x * factor;

    return {acc.x, acc.y, acc.z, ePot};
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace ---------------------------------------------------------------------------------------------------------

namespace Simulation { //-----------------------------------------------------------------------------------------------

CpuSimulator::CpuSimulator(Parameter* param, GpuEngine* engine) 
: mParameter(param)
, mEngine(engine)
, mRandom(std::random_device{}())
{
}
//----------------------------------------------------------------------------------------------------------------------

CpuSimulator::~CpuSimulator()
{
    // Erst den Worker anhalten; danach greift niemand mehr auf die Handles zu.
    stop();
}
//----------------------------------------------------------------------------------------------------------------------

void CpuSimulator::start()
{
    // Nicht zweimal starten: mThread.joinable() bleibt true, bis stop()
    // gejoint hat. Ohne diese Pruefung wuerde die Zuweisung an einen bereits
    // laufenden std::thread std::terminate ausloesen.
    if (mParameter == nullptr || mThread.joinable()) return;

    // hier warten bis wert geschrieben wurde
    mParameter->isRunning.store(true, std::memory_order_release);
    mThread  = std::thread(&CpuSimulator::run, this);
}
//----------------------------------------------------------------------------------------------------------------------

void CpuSimulator::stop()
{
    if (mParameter != nullptr)
    {
        mParameter->isRunning.store(false, std::memory_order_release);
    }

    if (mThread.joinable()) mThread.join();
}
//----------------------------------------------------------------------------------------------------------------------

bool CpuSimulator::swapInstances(GpuBuffer& buffer)
{
    return mInOutPut->swapInstances(buffer);
}
//----------------------------------------------------------------------------------------------------------------------

void CpuSimulator::run()
{
    // hier wirklich warten bis der wert gelesen wurde
    bool isRunning = mParameter->isRunning.load(std::memory_order_acquire);
    bool isInitzialsed = mParameter->isInitzialsed.load(std::memory_order_relaxed);

    if (!isInitzialsed)
    {
        initialise();
        mParameter->isInitzialsed.store(true, std::memory_order_release);
        
        assert(mEngine);
        mInOutPut = std::make_unique<InOutPutManager>(mEngine, uint32_t(mAtoms.size()));
        mInstances.resize(mAtoms.size());
        updateInstances();
        bool isOutPutReady = mInOutPut->uploadToGpu(mInstances);

        mParameter->isInitzialsed.store(true, std::memory_order_release);
        mParameter->isOutPutReady.store(isOutPutReady, std::memory_order_release);
    }

    mTheta = mParameter->theta.load(std::memory_order_relaxed);
    mBox   = mParameter->box.load(std::memory_order_relaxed);
    mDt    = mParameter->dt.load(std::memory_order_relaxed);

    while (isRunning)
    {
        auto start = std::chrono::steady_clock::now();
        step();
        auto end = std::chrono::steady_clock::now();
        printf("simulation step: %lfms\n", std::chrono::duration<double, std::milli>(end - start).count());

        assert(mEngine && !mInstances.empty());
        updateInstances();
        bool isOutPutReady = mParameter->isOutPutReady.load(std::memory_order_relaxed);
        mParameter->isOutPutReady.store(false, std::memory_order_release);
        if(!isOutPutReady) isOutPutReady = mInOutPut->uploadToGpu(mInstances);
        mParameter->isOutPutReady.store(isOutPutReady, std::memory_order_release);

        // hier nicht blockierend lesen, wenn gerade geschrieben wird weiter machen und beim nächsten mal lesen
        isRunning = mParameter->isRunning.load(std::memory_order_relaxed);
    }
}
//----------------------------------------------------------------------------------------------------------------------

void CpuSimulator::initialise()
{
    auto start = std::chrono::steady_clock::now();
    genNormalDistribution();
    auto end = std::chrono::steady_clock::now();
    printf("genNormalDistribution(): %lfms\n", std::chrono::duration<double, std::milli>(end - start).count());

    // genNormalDistribution() legt die Box fest; die lokalen Parameter
    // muessen deshalb erst danach geladen werden.
    mTheta = mParameter->theta.load(std::memory_order_relaxed);
    mBox   = mParameter->box.load(std::memory_order_relaxed);
    mDt    = mParameter->dt.load(std::memory_order_relaxed);

    start = std::chrono::steady_clock::now();
    buildTree();
    end = std::chrono::steady_clock::now();
    printf("buildTree():             %lfms\n", std::chrono::duration<double, std::milli>(end - start).count());

    Atoms tmpAtoms = mAtoms;
    TreeBuilder builder(mEngine);
//    start = std::chrono::steady_clock::now();
    builder.buildTree(tmpAtoms, mBox);
//    end = std::chrono::steady_clock::now();
//    printf("buildGpuTree():          %lfms\n", std::chrono::duration<double, std::milli>(end - start).count());

    // Schwerpunkt/Masse je Branch auf der GPU. EnerGrad liest diese Werte
    // spaeter direkt aus den Branch-Records.
    Averager averager(mEngine);

    start = std::chrono::steady_clock::now();
    const bool gpuComOk = averager.calculate
    (
        builder.gpuAtoms(),
        builder.gpuBranches(),
        builder.branchCount(),
        builder.gpuLevels(),
        builder.levelCount()
    );
    end = std::chrono::steady_clock::now();
    printf("gpu center of mass:      %lfms (%s)\n",
           std::chrono::duration<double, std::milli>(end - start).count(),
           gpuComOk ? "ok" : "failed");

    // Kraft auf der GPU. Der Baum liefert die bereits sortierten Atome und
    // die Branch-Records als Device-Buffer; der Sim-Thread startet nur den
    // Dispatch.
    EnerGrad enerGrad(mEngine);

    start = std::chrono::steady_clock::now();
    const bool gpuForceOk = enerGrad.calculate
    (
        builder.gpuAtoms(),
        builder.atomCount(),
        builder.gpuBranches(),
        builder.branchCount(),
        mBox,
        mTheta
    );
    end = std::chrono::steady_clock::now();
    printf("gpu acceleration:        %lfms (%s)\n",
           std::chrono::duration<double, std::milli>(end - start).count(),
           gpuForceOk ? "ok" : "failed");


    start = std::chrono::steady_clock::now();
    calculateCenterOfMass(mAtoms);
    end = std::chrono::steady_clock::now();
    printf("calculateCenterOfMass(): %lfms\n", std::chrono::duration<double, std::milli>(end - start).count());

    start = std::chrono::steady_clock::now();
    #pragma omp parallel for schedule(static) num_threads(omp_get_max_threads())
    for (int i = 0; i < int(mAtoms.size()); ++i)
    {
        calculateAcceleration(mAtoms[i], mAtoms);
    }
    end = std::chrono::steady_clock::now();
    printf("calculateAcceleration(): %lfms\n", std::chrono::duration<double, std::milli>(end - start).count());
}
//----------------------------------------------------------------------------------------------------------------------

void CpuSimulator::genNormalDistribution()
{
    using namespace Math;

    const auto  nAtoms = mParameter->nAtoms.load(std::memory_order_relaxed);
    const auto  freelength = mParameter->freelength.load(std::memory_order_relaxed);
    const float boxDim = cbrt(1.f*nAtoms) * freelength;
    const auto  box = vec3(boxDim, boxDim, boxDim);
    const float rStandard = 0.05f;
    const float rMax2     = boxDim * boxDim * 1.f / 16;

    mParameter->box.store(box, std::memory_order_relaxed);
    mAtoms.clear();
    mAtoms.resize(nAtoms);

    // Die Verteilungen einmal anlegen statt pro Atom und Versuch.
    std::normal_distribution<float> distX(0.f, box.x * rStandard);
    std::normal_distribution<float> distY(0.f, box.y * rStandard);
    std::normal_distribution<float> distZ(0.f, box.z * rStandard);
    //std::normal_distribution<float> distM(1.f, 1.f);


    // mRandom ist nicht threadsicher, deshalb bleibt die Erzeugung seriell.
    for (int i = 0; i < int(nAtoms); ++i)
    {
        while (true)
        {
            const vec3 p{distX(mRandom), distY(mRandom), distZ(mRandom)};

            if (dot(p, p) < rMax2)
            {
                mAtoms[i].pos  = p;
                mAtoms[i].mass = 1.f; //std::max(distM(mRandom), 1.f);
                break;
            }
        }
    }

    printf("Atoms ready!\n");
}
//----------------------------------------------------------------------------------------------------------------------

void CpuSimulator::buildTree()
{
    if (mAtoms.empty()) return;

    // Die Atome liegen in einer Box um den Ursprung. BoxOffset ist die
    // minimale Ecke, nicht die Kantenlaenge.
    const Math::vec3 box     = mBox;
    const Math::vec3 rootMin = box * -0.5f;

    // Phase 1: nur Indizes. order[i] ist der Atomindex, der nach dem Sortieren
    // an Position i steht. Der Vektor wird levelweise umsortiert; mAtoms bleibt
    // bis zum Schluss unveraendert.
    auto& order     = mOrder;
    auto& nextOrder = mNextOrder;

    order.resize(mAtoms.size());
    for (uint32_t i = 0; i < uint32_t(order.size()); ++i) order[i] = i;

    mBranches.clear();
    mBranches.reserve(mAtoms.size() / 2 + 1);
    mLevels.clear();

    // the root branch
    {
        Branch root;

        root.boxOffset = rootMin;
        root.box = box;
        root.atomsOffset = 0;
        root.parent = IndexMask;
        root.atomsSize[0] = uint32_t(mAtoms.size());
        std::fill(root.atomsSize + 1, root.atomsSize + 8, 0);
        std::fill(root.branchIds, root.branchIds + 8, IndexMask);

        mBranches.push_back(root);
        mLevels.push_back({0, 1});
    }

    auto& level     = mLevel;
    auto& nextLevel = mNextLevel;

    level.clear();
    level.push_back(0);

    // Breitensuche: Alle Kinder einer Ebene werden hintereinander angehaengt.
    // Dadurch liegen die Kinder eines Branches zusammen, und atomsOffset +
    // Summe von branchSize[0..o-1] ergibt den Kindindex fuer Oktant o.
    while (!level.empty())
    {
        assert(mBranches.size() <= mAtoms.size());

        nextLevel.clear();
        nextLevel.reserve(level.size() * 8);

        for (const auto branchId : level)
        {
            auto branch = mBranches[branchId];

            const auto halfBox = branch.box * 0.5f;
            const auto center  = branch.boxOffset + halfBox;
            const auto end     = branch.atomsOffset + branch.atomsSize[0];
            const auto size    = branch.atomsSize[0];
            branch.atomsSize[0] = 0;

            // 1. Atome auf die acht Unteroktanten aufteilen (zaehlen).
            if (size == 2)
            {
                auto& atomA = mAtoms[order[branch.atomsOffset]];
                auto& atomB = mAtoms[order[branch.atomsOffset + 1]];

                auto o = octant(atomA.pos, atomB.pos);
                atomA.parent = numberToOctant(o) | branchId;
                ++branch.atomsSize[o];

                o = ~o & 7;
                atomB.parent = numberToOctant(o) | branchId;
                ++branch.atomsSize[o];
            }
            else
            {
                for (uint32_t i = branch.atomsOffset; i < end; ++i)
                {
                    auto& atom = mAtoms[order[i]];

                    const auto o = octant(atom.pos, center);
                    atom.parent = numberToOctant(o) | branchId;

                    ++branch.atomsSize[o];
                }
            }

            // 2. Kinder anlegen und offsets bestimmen
            auto offset = branch.atomsOffset;
            uint32_t write[8] = {};
            for (uint32_t o = 0; o < 8; ++o)
            {
                const Math::vec3 newBoxOffset =
                {
                    (o & 1u) ? branch.boxOffset.x + halfBox.x : branch.boxOffset.x,
                    (o & 2u) ? branch.boxOffset.y + halfBox.y : branch.boxOffset.y,
                    (o & 4u) ? branch.boxOffset.z + halfBox.z : branch.boxOffset.z
                };

                // ein branch hat min 2 atome
                if (branch.atomsSize[o] > 1)
                {
                    Branch newBranch;
                    const uint32_t newBranchId = uint32_t(mBranches.size());
                    branch.branchIds[o] = newBranchId;

                    newBranch.atomsSize[0] = branch.atomsSize[o];
                    std::fill(newBranch.atomsSize + 1, newBranch.atomsSize + 8, 0);
                    std::fill(newBranch.branchIds, newBranch.branchIds + 8, IndexMask);
                    newBranch.atomsOffset  = offset;
                    newBranch.boxOffset    = newBoxOffset;
                    newBranch.box          = halfBox;
                    newBranch.parent       = numberToOctant(o) | branchId;

                    nextLevel.push_back(newBranchId);
                    mBranches.push_back(newBranch);
                }

                write[o] = offset;
                offset  += branch.atomsSize[o];
            }

            // umsortieren
            nextOrder.resize(end - branch.atomsOffset);
            for (uint32_t i = branch.atomsOffset; i < end; ++i)
            {
                const auto aId = order[i];
                const auto& atom = mAtoms[aId];
                auto o = octantToNumber(atom.parent);
                nextOrder[write[o] - branch.atomsOffset] = aId;
                ++write[o];
            }

            std::copy(nextOrder.begin(), nextOrder.end(), order.begin() + branch.atomsOffset);
            mBranches[branchId] = branch;
        }

        if (!nextLevel.empty())
        {
            const uint32_t begin = mLevels.back().end;
            const uint32_t end   = begin + uint32_t(nextLevel.size());
            mLevels.push_back({begin, end});
        }
        level.swap(nextLevel);
    }

    // finales umsortieren
    mSortedAtoms.clear();
    mSortedAtoms.reserve(mAtoms.size());
    for (const auto aId : order) mSortedAtoms.push_back(mAtoms[aId]);
    mAtoms.swap(mSortedAtoms);

    mNextAtoms.resize(mAtoms.size());
    mErrors.resize(mAtoms.size());
}
//----------------------------------------------------------------------------------------------------------------------

void CpuSimulator::wrapPositions(Atoms& atoms)
{
    const Math::vec3 box = mBox;

    // Minimum-Image: Positionen in [-box/2, box/2) zurueckfalten. Ohne das
    // laufen die Atome ueber viele Schritte aus der Box und sowohl der Baum
    // als auch calculatePeriodicDistance() werden ungueltig.
    #pragma omp parallel for schedule(static) num_threads(omp_get_max_threads())
    for (int i = 0; i < int(atoms.size()); ++i)
    {
        auto& p = atoms[i].pos;

        p.x -= box.x * std::floor(p.x / box.x + 0.5f);
        p.y -= box.y * std::floor(p.y / box.y + 0.5f);
        p.z -= box.z * std::floor(p.z / box.z + 0.5f);
    }
}
//----------------------------------------------------------------------------------------------------------------------

void CpuSimulator::calculateCenterOfMass(const Atoms& atoms)
{
    for (int l = mLevels.size() - 1; l >= 0; --l) 
    {
        const auto begin = mLevels[l].begin;
        const auto end = mLevels[l].end;

        for (auto b = begin; b < end; ++b) 
        {
            auto& branch = mBranches[b];
            branch.mass = 0.f;
            branch.com  = {0.f, 0.f, 0.f};
            auto aId = branch.atomsOffset;

            for (unsigned o = 0; o < 8; ++o) 
            {
                // atoms
                if (branch.atomsSize[o] == 1) 
                {
                    const auto& atom = atoms[aId];
                    branch.mass += atom.mass;
                    branch.com  += atom.pos * atom.mass;

                    ++aId;
                    continue;
                }

                // child branches
                if (branch.branchIds[o] != IndexMask) 
                {
                    const auto& cbranch = mBranches[branch.branchIds[o]];
                    branch.mass += cbranch.mass;
                    branch.com  += cbranch.com * cbranch.mass;

                    aId += branch.atomsSize[o];
                }
            }

            if (branch.mass > 0) 
            {
                branch.com /= branch.mass;
            }
        }
    }
}
//----------------------------------------------------------------------------------------------------------------------

void CpuSimulator::step()
{
    // Parameter koennen sich zur Laufzeit aendern.
    mTheta = mParameter->theta.load(std::memory_order_relaxed);
    mDt    = mParameter->dt.load(std::memory_order_relaxed);
    mBox   = mParameter->box.load(std::memory_order_relaxed);

    // Positionen zuerst in die periodische Box zurueckfalten, damit Baum und
    // Minimum-Image-Distanzen gueltig bleiben.
    wrapPositions(mAtoms);

    // Vollstaendiger Neuaufbau statt inkrementellem Wiedereinsortieren: Die
    // Sortierung haelt die Atom-Ranges zusammenhaengend und ist bei diesem
    // Layout deutlich einfacher als das Verschieben einzelner Atome.
    // mNextAtoms wird in firstIntegral() ohnehin komplett neu befuellt.
    buildTree();

    firstIntegral();
    calculateCenterOfMass(mNextAtoms);

    const int maxIterations = 100;
    float oldError          = 1e5f;

    int iteration = 0;
    for (; iteration < maxIterations; ++iteration)
    {
        #pragma omp parallel for schedule(guided) num_threads(omp_get_max_threads())
        for (int i = 0; i < int(mNextAtoms.size()); ++i)
        {
            calculateAcceleration(mNextAtoms[i], mNextAtoms);
        }

        secondIntegral();
        calculateCenterOfMass(mNextAtoms);

        const float error = reduceMaxError();

        if (error < 1e-5f || std::fabs(error - oldError) < 1e-5f) break;

        oldError = error;
    }

    printf("Iterationr: %5d ", iteration);

    integrateVelocities();

    mAtoms.swap(mNextAtoms);
}
//----------------------------------------------------------------------------------------------------------------------

void CpuSimulator::calculateAcceleration(Atom& atom, const Atoms& atoms)
{
    uint32_t rootIdx  = atom.parent & IndexMask;
    uint32_t rootOct  = octantToNumber(atom.parent);

    const Branch*  root     = &mBranches[rootIdx];
    const Branch*  wBranch  = root;
    const float thetaSquare = mTheta * mTheta;

    atom.acc  = {0.f, 0.f, 0.f};
    atom.epot = 0.f;

    uint32_t oct = 0;
    uint32_t offset = root->atomsOffset;
    
    while (wBranch != nullptr)
    {
        for (; oct < 8; ++oct)
        {
            // scip the own leaf
            if (wBranch == root && oct == rootOct) 
            {
                offset += wBranch->atomsSize[oct];
                continue;
            }

            // scip, if the leaf is empty
            if (wBranch->atomsSize[oct] == 0) continue;

            const bool isBranch = wBranch->atomsSize[oct] > 1;
            const Branch* childBranch = isBranch ? &mBranches[wBranch->branchIds[oct]] : nullptr;

            const Math::vec3 rOther = isBranch ? childBranch->com : atoms[offset].pos;
            const Math::vec3 r      = calculatePeriodicDistance(atom.pos, rOther, mBox);

            const float tet2 = isBranch ? Math::dot(childBranch->box, childBranch->box) / Math::dot(r, r) : 0;
            const float wait = (isBranch ? childBranch->mass : atoms[offset].mass);
            
            if (tet2 > thetaSquare)
            {
                // Abstieg in den Baum
                wBranch = childBranch;
                oct = 0;
                offset = wBranch->atomsOffset;
                break;
            }

            Math::vec4 eGrad = enerGrad(r) * wait;
            offset += wBranch->atomsSize[oct];

            atom.acc  += Math::vec3{eGrad.x, eGrad.y, eGrad.z};
            atom.epot += eGrad.w * atom.mass;
        }

        // we are in a child node and jumb to the had of the outer loop.
        if (oct < 8) continue;

        // we are at the end and we go one order higher
        if (wBranch == root)
        {
            rootIdx = root->parent & IndexMask;
            rootOct = octantToNumber(root->parent);

            root    = rootIdx != IndexMask ? &mBranches[rootIdx] : nullptr;
            wBranch = root;

            // we start at 0
            oct     = 0;
            if(wBranch != nullptr) offset = wBranch->atomsOffset;
        }
        // only the currend working branch is at the end and have to go up.
        else 
        {
            uint32_t idx = wBranch->parent & IndexMask;

            // we start at the next octant
            oct      = octantToNumber(wBranch->parent) + 1;
            wBranch  = idx != IndexMask ? &mBranches[idx] : nullptr;
            if (wBranch != nullptr)
            {
                offset = wBranch->atomsOffset;
                for (uint32_t o = 0; o < oct; ++o) offset += wBranch->atomsSize[o];
            }
        }
    }
}
//----------------------------------------------------------------------------------------------------------------------

void CpuSimulator::firstIntegral()
{
    #pragma omp parallel for schedule(static) num_threads(omp_get_max_threads())
    for (int i = 0; i < int(mAtoms.size()); ++i)
    {
        const Atom& atom = mAtoms[i];
        const Math::vec3 dr = atom.vel * mDt + atom.acc * mDt * mDt * 0.5f;
        mNextAtoms[i] = atom;
        mNextAtoms[i].pos += dr;
    }
}
//----------------------------------------------------------------------------------------------------------------------

void CpuSimulator::secondIntegral()
{
    #pragma omp parallel for schedule(static) num_threads(omp_get_max_threads())
    for (int i = 0; i < int(mAtoms.size()); ++i)
    {
        const Math::vec3 acc  = mAtoms[i].acc / 3.f + mNextAtoms[i].acc / 6.f;
        const Math::vec3 rOld = mNextAtoms[i].pos;

        const Math::vec3 dr = mAtoms[i].vel * mDt + acc * mDt * mDt;
        mNextAtoms[i].pos = mAtoms[i].pos + dr;

        mErrors[i] = Math::length(mNextAtoms[i].pos - rOld) / mDt;
    }
}
//----------------------------------------------------------------------------------------------------------------------

float CpuSimulator::reduceMaxError()
{
    float maxError = 0.0f;

    #pragma omp parallel for reduction(max:maxError) schedule(static)
    for (int i = 0; i < int(mErrors.size()); ++i)
    {
        maxError = std::max(maxError, mErrors[i]);
    }

    return maxError;
}
//----------------------------------------------------------------------------------------------------------------------

void CpuSimulator::integrateVelocities()
{
    #pragma omp parallel for schedule(static) num_threads(omp_get_max_threads())
    for (int i = 0; i < int(mAtoms.size()); ++i)
    {
        const Math::vec3 acc = (mAtoms[i].acc + mNextAtoms[i].acc) / 2.f;
        mNextAtoms[i].vel += acc * mDt;
    }
}
//----------------------------------------------------------------------------------------------------------------------

void CpuSimulator::updateInstances()
{
    #pragma omp parallel for schedule(static) num_threads(omp_get_max_threads())
    for (int i = 0; i < int(mAtoms.size()); ++i) 
    {
        mInstances[i].acceleration[0] = mAtoms[i].acc[0];
        mInstances[i].acceleration[1] = mAtoms[i].acc[1];
        mInstances[i].acceleration[2] = mAtoms[i].acc[2];

        mInstances[i].position[0] = mAtoms[i].pos[0] / mBox.x;
        mInstances[i].position[1] = mAtoms[i].pos[1] / mBox.y;
        mInstances[i].position[2] = mAtoms[i].pos[2] / mBox.z;

        mInstances[i].velocity[0] = mAtoms[i].vel[0];
        mInstances[i].velocity[1] = mAtoms[i].vel[1];
        mInstances[i].velocity[2] = mAtoms[i].vel[2];
    }
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------
