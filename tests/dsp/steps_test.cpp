#include "DeviceTests.h"
#include "EffectMeasurements.h"
#include "Spectrum.h"
#include "dsp/core/Math.h"
#include "dsp/devices/steps/StepsDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

namespace
{
constexpr int step = 6000;                      // a sixteenth at 120 BPM and 48 kHz

/** The device with rows drawn. */
Factory withRows (std::vector<std::pair<std::string, std::string>> rows)      { return withDefaults (StepsDevice::create, {}, std::move (rows)); }

const Factory busy = withRows ({ { "volume", "100 40 20 80 100" }, { "filter", "-60 0 50" }, { "pan", "-80 80" }, { "pitch", "0 0 12 -7" }, { "repeat", "1 1 1 4 1 2" }, { "reverse", "0 0 1 0 0 0 1" } });

double levelOf (const std::vector<float>& x, int start, int length)
{
    double sum = 0;
    for (int i = start; i < start + length; ++i) sum += (double) (x[(std::size_t) i] * x[(std::size_t) i]);
    return std::sqrt (sum / length);
}

Stereo through (const Factory& factory, Stereo audio, double startBeat = 0)
{
    run (*prepared (factory), audio, 512, {}, nullptr, startBeat);
    return audio;
}
}

TEST_CASE ("step effects pass the common checks", "[dsp][steps]")
{
    checkCommon (StepsDevice::create);
    checkCommon (busy);
}

TEST_CASE ("step effects without any drawn steps only delay by their latency", "[dsp][steps]")
{
    checkLatency (*prepared (StepsDevice::create));
    const auto input = noise (0.5f, 48000);
    const auto output = through (StepsDevice::create, input);
    double worst = 0;
    for (std::size_t i = 12; i < input.size(); ++i) worst = std::max (worst, (double) std::abs (output.left[i] - input.left[i - 12]));
    CHECK (worst < 1.0e-6);
}

TEST_CASE ("volume and pan follow their rows on the beat", "[dsp][steps]")
{
    const auto audio = through (withRows ({ { "volume", "100 0 50" } }), sine (1000, 0.5f, 48000, step * 6));
    const double full = 0.5 / std::sqrt (2.0);
    for (auto [index, wanted] : { std::pair (0, 1.0), std::pair (1, 0.0), std::pair (2, 0.5), std::pair (3, 1.0), std::pair (4, 0.0) })
    {
        INFO ("step " << index);
        CHECK (levelOf (audio.left, index * step + 600, step - 700) / full == Approx (wanted).margin (0.01));
    }

    const auto placed = through (withRows ({ { "pan", "-100 100" } }), sine (1000, 0.5f, 48000, step * 2));
    CHECK (levelOf (placed.right, 600, step - 700) < 1.0e-6);
    CHECK (levelOf (placed.left, step + 600, step - 700) < 1.0e-6);
    CHECK (levelOf (placed.left, 600, step - 700) / full == Approx (1.0).margin (0.01));
}

TEST_CASE ("the filter row takes away highs below and lows above the middle", "[dsp][steps]")
{
    const auto level = [] (std::string row, double hz)
    {
        const auto audio = through (withRows ({ { "filter", std::move (row) } }), sine (hz, 0.5f, 48000, step * 4));
        return 20.0 * std::log10 (levelOf (audio.left, step, step * 3) * std::sqrt (2.0) / 0.5);
    };
    CHECK (level ("-50 -50", 8000) < -20.0);
    CHECK (level ("-50 -50", 100) == Approx (0.0).margin (0.5));
    CHECK (level ("50 50", 60) < -20.0);
    CHECK (level ("50 50", 7000) == Approx (0.0).margin (0.5));
}

TEST_CASE ("repeats play the beginning of a step again, and reverse what came before it", "[dsp][steps]")
{
    const auto input = noise (0.5f, step * 4);
    const auto repeated = through (withRows ({ { "repeat", ". . 4 ." } }), input), backward = through (withRows ({ { "reverse", ". . 1 ." } }), input);
    double worstRepeat = 0, worstReverse = 0;

    for (int i = 400; i < step / 4 - 20; ++i)
        for (int part = 1; part < 4; ++part)
            worstRepeat = std::max (worstRepeat, (double) std::abs (repeated.left[(std::size_t) (2 * step + part * step / 4 + i + 12)] - input.left[(std::size_t) (2 * step + i)]));

    for (int i = 400; i < step - 20; ++i)
        worstReverse = std::max (worstReverse, (double) std::abs (backward.left[(std::size_t) (2 * step + i + 12)] - input.left[(std::size_t) (2 * step - i)]));

    CHECK (worstRepeat < 0.002);
    CHECK (worstReverse < 0.002);
}

TEST_CASE ("the pitch row shifts by semitones", "[dsp][steps]")
{
    const auto audio = through (withRows ({ { "pitch", "12 12" } }), sine (500, 0.5f, 48000, 96000));
    CHECK (levelAt ({ audio.left.begin() + 24000, audio.left.end() }, 1000, 48000) > -9.0);
    CHECK (levelAt ({ audio.left.begin() + 24000, audio.left.end() }, 500, 48000) < -40.0);
}

TEST_CASE ("a bar of steps sounds the same after a seek", "[dsp][steps]")
{
    // Two bars of the same sound, and the second bar alone after one bar to know it by.
    const auto bar = noise (0.4f, 96000);
    Stereo twice (192000);
    for (std::size_t i = 0; i < twice.size(); ++i) { twice.left[i] = bar.left[i % 96000]; twice.right[i] = bar.right[i % 96000]; }

    const auto rows = withRows ({ { "volume", "100 40 0 80" }, { "repeat", "1 1 1 4" }, { "reverse", "0 0 1 0" } });
    const auto whole = through (rows, twice), elsewhere = through (rows, twice, 32);
    CHECK (differenceDb (whole, elsewhere, 1) < -90.0);
}

TEST_CASE ("no row clicks under a steady tone", "[dsp][steps]")
{
    // What a step adds to a low sine far above it is the sharpness of its edges.
    const auto edges = [] (const Factory& factory)
    {
        auto audio = through (factory, sine (100, 0.5f, 48000, 96000));
        float worst = 0;
        for (std::size_t i = 100; i < audio.size(); ++i)
            worst = std::max (worst, std::abs (audio.left[i] - 3 * audio.left[i - 1] + 3 * audio.left[i - 2] - audio.left[i - 3]));
        return worst;
    };
    // A filter that jumps over its whole range sheds what it holds, which is heard as part of the step.
    CHECK (edges (withRows ({ { "volume", "100 0" } })) < 0.005f);
    CHECK (edges (withRows ({ { "filter", "-100 0 100" } })) < 0.02f);
    CHECK (edges (withRows ({ { "pan", "-100 100" } })) < 0.005f);
    CHECK (edges (withRows ({ { "repeat", "1 4 8 3" } })) < 0.004f);
    CHECK (edges (withRows ({ { "reverse", "0 1" } })) < 0.004f);
}

TEST_CASE ("rows are checked and printed as they were written", "[dsp][steps]")
{
    using namespace daw::dsp::steps;
    CHECK (parseLane (volume, "100 a").data == nullptr);
    CHECK (parseLane (volume, "101").error == "'101' is not a number from 0 to 100, or a dot");
    CHECK (parseLane (pitch, "-25").data == nullptr);
    CHECK (parseLane (repeat, "0").data == nullptr);
    std::string tooLong;
    for (int i = 0; i < 33; ++i) tooLong += "1 ";
    CHECK (parseLane (repeat, tooLong).data == nullptr);

    const auto row = std::static_pointer_cast<const LaneSteps> (parseLane (filter, "-20 . 40, 100").data);
    REQUIRE (row != nullptr);
    CHECK (row->size == 4);
    CHECK (row->at (-1) == 100);
    CHECK (row->at (4) == -20);
    CHECK (printLane (filter, std::span (row->values).first (4)) == "-20 . 40 100");
    CHECK (printLane (filter, std::array { 0.0f, 0.0f, 0.0f }) == ". . .");
}

TEST_CASE ("steps without a shift are in time again after one with it", "[dsp][steps]")
{
    const auto input = noise (0.4f, step * 16);
    const auto output = through (withRows ({ { "pitch", ". 12 . . . -7 . ." } }), input);
    double worst = 0;
    for (int s : { 2, 3, 4, 6, 7, 8, 10 })
        for (int i = 300; i < step - 20; ++i) worst = std::max (worst, (double) std::abs (output.left[(std::size_t) (s * step + i + 12)] - input.left[(std::size_t) (s * step + i)]));
    CHECK (worst < 1.0e-6);

    // And one with it is the same wherever playing began.
    Stereo twice (192000);
    const auto bar = noise (0.4f, 96000);
    for (std::size_t i = 0; i < twice.size(); ++i) { twice.left[i] = bar.left[i % 96000]; twice.right[i] = bar.right[i % 96000]; }
    const auto rows = withRows ({ { "pitch", ". . 12 . . . -7 ." } });
    CHECK (differenceDb (through (rows, twice), through (rows, twice, 32), 24000) < -90);
}
