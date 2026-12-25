#include "dsp/analysis/LowAlignment.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <numbers>

using namespace daw::dsp;
using Catch::Approx;

namespace
{
/** Kicks at 50 Hz, two a second, this much later and at this phase. */
LowSignal hits (double milliseconds, double phase = 0, double rate = 48000)
{
    std::vector<float> audio ((std::size_t) (4 * rate));
    for (std::size_t i = 0; i < audio.size(); ++i)
    {
        const double time = std::fmod ((double) i / rate - milliseconds * 0.001 + 0.5, 0.5);
        audio[i] = (float) (0.5 * std::exp (-time * 8) * std::sin (2 * std::numbers::pi * 50 * time + phase));
    }

    LowSignal low;
    low.prepare (rate);
    for (std::size_t start = 0; start < audio.size(); start += 500) low.process (audio.data() + start, audio.data() + start, (int) std::min<std::size_t> (500, audio.size() - start));
    return low;
}
}

TEST_CASE ("two low sounds are compared by how their waves add up", "[analysis][low]")
{
    for (const double rate : { 44100.0, 96000.0 })
    {
        INFO (rate);
        const auto same = alignmentOf (hits (0, 0, rate), hits (0, 0, rate));
        CHECK (same.now == Approx (3.0f).margin (0.05));
        CHECK (same.delay == Approx (0).margin (0.3));

        // Half a wave of 50 Hz later they cancel; that much earlier they don't.
        const auto late = alignmentOf (hits (0, 0, rate), hits (10, 0, rate));
        CHECK (late.now < -5);
        CHECK (late.best > 2.5f);
        CHECK (late.delay == Approx (-10).margin (0.5));

        const auto inverted = alignmentOf (hits (0, 0, rate), hits (0, std::numbers::pi, rate));
        CHECK (inverted.now < -20);
        CHECK (inverted.flipped == Approx (3.0f).margin (0.05));
    }
}

TEST_CASE ("only the time that both sounds play counts, at their levels", "[analysis][low]")
{
    LowSignal silent;
    silent.prepare (48000);
    const std::vector<float> nothing (192000);
    silent.process (nothing.data(), nothing.data(), (int) nothing.size());
    CHECK (alignmentOf (hits (0), silent).seconds == 0);
    CHECK (alignmentOf (LowSignal(), LowSignal()).seconds == 0);

    // What is much quieter can't take much away.
    CHECK (alignmentOf (hits (0), hits (0, std::numbers::pi), 1.0f, 0.05f).now > -0.5f);
}
