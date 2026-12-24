#include "SampleTests.h"
#include "StepLevels.h"
#include "../Allocations.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <thread>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

namespace
{
std::unique_ptr<Processor> create()     { return std::make_unique<StepLevels>(); }
}

TEST_CASE ("a device with texts passes the common checks", "[dsp][data]")
{
    checkCommon (create);
    checkNoClicks (create);
}

TEST_CASE ("replacing a text while a note sounds gives no click and no allocation", "[dsp][data]")
{
    auto device = prepared (create);
    const NoteEvent note { NoteEvent::Type::on, 0, 1 };
    Stereo audio (512 * 200);
    int allocations = 0;

    for (std::size_t b = 0; b < 200; ++b)
    {
        // What it replaces is freed here, on the thread that sets it.
        if (b % 10 == 5) device->setData (0, device->prepareData (0, b % 20 == 5 ? "0.1" : "1").data);

        Block block { audio.left.data() + b * 512, audio.right.data() + b * 512, 512 };
        block.events = std::span (&note, b == 0 ? 1 : 0);
        allocations += daw::test::allocationsIn ([&] { device->process (block); });
    }

    CHECK (allocations == 0);
    const std::span<const float> left (audio.left);
    const float steady = roughness (left.subspan (512 * 3, 512));
    CHECK (steady == Approx (std::pow (twoPi * 200 / 48000, 2)).epsilon (0.02));
    // A change of level is a slope of ten milliseconds and never a jump.
    CHECK (roughness (left.subspan (512 * 3)) < steady + 0.9f / 480);

    const auto peak = [&] (std::size_t block) { return *std::max_element (left.begin() + (long) (block * 512), left.begin() + (long) (block * 512 + 512)); };
    CHECK (peak (4) == Approx (1).margin (0.001));
    CHECK (peak (12) == Approx (0.1).margin (0.001));
}

TEST_CASE ("texts can arrive from another thread while the device plays", "[dsp][data]")
{
    auto device = prepared (create);
    std::atomic<bool> isDone { false };

    std::thread sender ([&]
    {
        for (int i = 0; i < 3000; ++i) device->setData (0, device->prepareData (0, i % 2 == 0 ? "0.5 0.25" : "1").data);
        isDone = true;
    });

    const NoteEvent note { NoteEvent::Type::on, 0, 1 };
    Stereo audio (64);

    for (bool isFirst = true; ! isDone; isFirst = false)
    {
        Block block { audio.left.data(), audio.right.data(), 64 };
        block.events = std::span (&note, isFirst ? 1 : 0);
        std::fill (audio.left.begin(), audio.left.end(), 0.0f);
        device->process (block);
        for (float x : audio.left) if (! (std::abs (x) <= 1.0f)) FAIL ("a wrong level");
    }

    sender.join();
}
