#include "devices/SampleLoader.h"
#include "dsp/synth/FactoryTables.h"
#include <catch2/catch_test_macros.hpp>
#include <future>

using namespace daw;

// Each test runs in a program of its own. This one ends while the job goes on, and what the job needs
// was made after the loader's threads: if it went first, the program would crash or never end.
TEST_CASE ("the program waits for what is still loading before it ends", "[devices][loader]")
{
    auto hasBegun = std::make_shared<std::promise<void>>();
    auto begun = hasBegun->get_future();

    devices::loaderThreads().addJob ([hasBegun]
    {
        const auto& tables = dsp::FactoryTables::shared();
        (void) tables.table (0);
        hasBegun->set_value();
        juce::Thread::sleep (300);
        for (int i = 1; i < 12; ++i) (void) tables.table (i);
    });

    begun.wait();
    CHECK (devices::loaderThreads().getNumJobs() == 1);
}
