#include "dsp/core/BuiltOnDemand.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>
#include <chrono>

using namespace daw::dsp;
using namespace std::chrono_literals;

namespace
{
/** As every program does before main() returns. */
struct EndWorkers final : Catch::EventListenerBase
{
    using EventListenerBase::EventListenerBase;
    void testRunEnded (const Catch::TestRunStats&) override     { BackgroundWorker::endAll(); }
};

CATCH_REGISTER_LISTENER (EndWorkers)

template <typename Condition>
bool comesTrue (Condition condition)
{
    for (int i = 0; i < 1000 && ! condition(); ++i) std::this_thread::sleep_for (5ms);
    return condition();
}
}

TEST_CASE ("a worker works each time it is woken, until it goes", "[core]")
{
    std::atomic<int> count { 0 };
    {
        BackgroundWorker worker { [&] { ++count; } };
        worker.wake();
        CHECK (comesTrue ([&] { return count == 1; }));
        worker.wake();
        CHECK (comesTrue ([&] { return count == 2; }));
    }
    CHECK (count == 2);
}

TEST_CASE ("what a worker is making is finished when it goes, and the rest isn't begun", "[core]")
{
    std::atomic<bool> hasBegun { false };
    std::atomic<int> made { 0 };
    {
        BuiltOnDemand<int> things;
        for (int i = 0; i < 3; ++i)
            things.add ([&, i] { hasBegun = true; std::this_thread::sleep_for (100ms); ++made; return std::make_shared<const int> (i); });

        for (int i = 0; i < 3; ++i) CHECK (things.ifReady (i) == nullptr);
        REQUIRE (comesTrue ([&] { return hasBegun.load(); }));
    }
    CHECK (made >= 1);
    CHECK (made < 3);
}
