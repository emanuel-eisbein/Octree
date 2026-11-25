#include "Simulator.h"
#include "Simulation/Inizialiser.h"
#include "Gpu/BufferFactory.h"


#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

using namespace Simulation;
using namespace Gpu;

namespace {

} // namespace ---------------------------------------------------------------------------------------------------------

Simulator::Simulator(Parameter* param, VulkanEngine* engine)
    : mParameter(param)
    , mEngine(engine)
{
}
//----------------------------------------------------------------------------------------------------------------------

Simulator::~Simulator()
{
    // Erst den Worker anhalten; danach greift niemand mehr auf die Handles zu.
    stop();
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::start()
{
    if (mParameter == nullptr)
    {
        return;
    }

    // hier warten bis wert geschrieben wurde
    mParameter->isRunning.store(true, std::memory_order_release);
    mThread  = std::thread(&Simulator::run, this);
}
//----------------------------------------------------------------------------------------------------------------------

void Simulator::stop()
{
    if (mParameter != nullptr)
    {
        // hier wareten bis wert geschrieben wurde
        mParameter->isRunning.store(false, std::memory_order_release);
    }

    if (mThread.joinable())
    {
        mThread.join();
    }
}
//----------------------------------------------------------------------------------------------------------------------



void Simulator::run()
{
    // hier wirklich warten bis der wert gelesen wurde
    bool isRunning = mParameter->isRunning.load(std::memory_order_acquire);
    bool isInitzialsed = mParameter->isInitzialsed.load(std::memory_order_relaxed);

    if (!isInitzialsed)
    {
        Initializer initer(mParameter, mEngine);
        initer.genNormalDistribution();
        auto atoms = initer.createAtomsBuffer();
        auto* factory = mEngine->bufferFactory();

        factory->destroyBuffer(&atoms);
    }

    while (isRunning)
    {
        printf("I'm working!\n");

        // to simulate havy work
        std::this_thread::sleep_for(std::chrono::seconds(1));
        
        // hier nicht blockierend lesen, wenn gerade geschrieben wird weiter machen und beim nächsten mal lesen
        isRunning = mParameter->isRunning.load(std::memory_order_relaxed);
    }
}
//----------------------------------------------------------------------------------------------------------------------
