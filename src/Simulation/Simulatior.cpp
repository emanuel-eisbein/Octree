#include "Simulatior.h"


#include <chrono>
#include <cstdio>
#include <thread>


using namespace Simulation;
using namespace Gpu;

namespace {

} // namespace ---------------------------------------------------------------------------------------------------------

Simulatior::Simulatior(Parameter* param, VulkanEngine* engine)
    : mParameter(param)
    , mEngine(engine)
{
}
//----------------------------------------------------------------------------------------------------------------------

Simulatior::~Simulatior()
{
    // Erst den Worker anhalten; danach greift niemand mehr auf die Handles zu.
    stop();
}
//----------------------------------------------------------------------------------------------------------------------

void Simulatior::start()
{
    if (mParameter == nullptr)
    {
        return;
    }

    // hier warten bis wert geschrieben wurde
    mParameter->isRunning.store(true, std::memory_order_release);
    mThread  = std::thread(&Simulatior::run, this);
}
//----------------------------------------------------------------------------------------------------------------------

void Simulatior::stop()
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



void Simulatior::run()
{
    // hier wirklich warten bis der wert gelesen wurde
    bool isRunning = mParameter->isRunning.load(std::memory_order_acquire);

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
