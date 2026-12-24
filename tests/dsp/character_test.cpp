#include "EffectMeasurements.h"
#include "dsp/core/Math.h"
#include "dsp/devices/character/CharacterDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

namespace
{
using P = CharacterParameters;
constexpr std::array models { (float) P::optical, (float) P::transistor, (float) P::tube, (float) P::bus };

Factory with (std::vector<Preset> settings)
{
    settings.insert (settings.begin(), { "autoMakeup", 0 });
    return withDefaults (CharacterDevice::create, std::move (settings));
}

/** The gain in dB over time, every half millisecond, for a tone of 2 kHz whose level steps up and down again. */
std::vector<double> gainsFor (std::vector<Preset> settings, float quiet, float loud, double loudFrom, double loudFor, double seconds)
{
    settings.push_back ({ "color", 0 });
    auto device = prepared (with (std::move (settings)));
    auto audio = sine (2000, 1, 48000, (std::size_t) (seconds * 48000));
    std::vector<float> levels (audio.size());
    for (std::size_t i = 0; i < audio.size(); ++i)
    {
        const double t = (double) i / 48000;
        levels[i] = dbToGain (t >= loudFrom && t < loudFrom + loudFor ? loud : quiet);
        audio.left[i] = audio.right[i] = audio.left[i] * levels[i];
    }
    const auto input = audio.left;
    run (*device, audio, 512);

    const auto late = (std::size_t) device->latencySamples();
    std::vector<double> gains;
    for (std::size_t i = 0; i + 24 + late < input.size(); i += 24)
    {
        float in = 0, out = 0;
        for (std::size_t n = i; n < i + 24; ++n) { in = std::max (in, std::abs (input[n])); out = std::max (out, std::abs (audio.left[n + late])); }
        gains.push_back (gainToDb (out / in));
    }
    return gains;
}

/** Seconds after a time until the gain has covered 63 % of its way to where it is `until`. */
double timeOf (const std::vector<double>& gains, double from, double until)
{
    const auto at = [] (double seconds) { return (std::size_t) (seconds * 2000); };
    const double start = gains[at (from) - 2], end = gains[at (until) - 2], goal = start + 0.632 * (end - start);
    for (auto i = at (from) + 2; i < at (until); ++i) if ((end > start) == (gains[i] >= goal)) return (double) (i - at (from) - 2) / 2000;
    return until - from;
}
}

TEST_CASE ("the character compressor passes the common checks", "[dsp][character]")
{
    for (float model : models) checkCommon (withDefaults (CharacterDevice::create, { { "model", model }, { "threshold", -30 } }));
}

TEST_CASE ("nothing about the character compressor clicks", "[dsp][character]")
{
    for (float model : models) checkNoClicks (withDefaults (CharacterDevice::create, { { "model", model }, { "threshold", -24 } }));
}

TEST_CASE ("the character compressor turns steady sound down as its curve says", "[dsp][character]")
{
    for (float model : models)
        for (float ratio : { 2.0f, 4.0f, 20.0f })
        {
            GainCell::Settings cell { (P::Model) (int) model, -24, ratio };
            for (float level : { -40.0f, -20.0f, -12.0f, -3.0f })
            {
                const auto gains = gainsFor ({ { "model", model }, { "threshold", -24 }, { "ratio", ratio }, { "attack", 0 } }, level, level, 0, 1, 1.5);
                INFO (P::models[(std::size_t) model] << ", ratio " << ratio << ", " << level << " dB");
                CHECK (-gains.back() == Approx (GainCell::reductionFor (level, cell)).margin (0.7));
            }
        }
}

TEST_CASE ("each model turns down and lets go in its own time", "[dsp][character]")
{
    for (float model : models)
        for (float place : { 0.0f, 100.0f })
        {
            const GainCell::Settings cell { (P::Model) (int) model, -24, 4, place * 0.01, place * 0.01 };
            const double attack = GainCell::attackSeconds (cell), release = GainCell::releaseSeconds (cell);
            const auto gains = gainsFor ({ { "model", model }, { "threshold", -24 }, { "ratio", 4 }, { "attack", place }, { "release", place } }, -40, -6, 0.5, 1.5, 6);
            const double down = timeOf (gains, 0.5, 2.0), up = timeOf (gains, 2.0, 5.9);
            INFO (P::models[(std::size_t) model] << " at " << place << " %: " << down * 1000 << " ms down for " << attack * 1000 << ", " << up * 1000 << " ms up for " << release * 1000);
            CHECK ((down < attack * 2 + 0.002 && down > attack * 0.3 - 0.001));
            if (model != (float) P::optical) CHECK ((up < release * 1.6 + 0.12 && up > release * 0.6));
        }
}

TEST_CASE ("optical lets go in two steps, the second longer after a long passage", "[dsp][character]")
{
    const auto left = [] (double loudFor)
    {
        const auto gains = gainsFor ({ { "model", P::optical }, { "threshold", -30 }, { "ratio", 6 } }, -50, -6, 0.5, loudFor, loudFor + 2);
        return -gains[(std::size_t) ((0.5 + loudFor + 0.6) * 2000)];
    };
    const double afterHit = left (0.06), afterPassage = left (2.5);
    INFO (afterHit << " dB left after a hit, " << afterPassage << " after a long passage");
    CHECK (afterPassage > afterHit + 2);
    CHECK (afterPassage < 12);
}

TEST_CASE ("the color of each model is what its description says", "[dsp][character]")
{
    const auto settled = [] (float model, float threshold, float color)
    {
        auto device = prepared (with ({ { "model", model }, { "threshold", threshold }, { "color", color }, { "ratio", 10 }, { "release", 80 }, { "makeup", threshold < -10 ? 10.0f : 0.0f } }));
        auto audio = sine (400, 0.4f, 48000, 96000);
        run (*device, audio, 512);
        return std::vector<float> (audio.left.end() - 48000, audio.left.end());
    };
    const auto harmonic = [&] (float model, float threshold, int n, float color = 100)
    {
        const auto x = settled (model, threshold, color);
        return levelAt (x, 400 * n, 48000) - levelAt (x, 400, 48000);
    };
    const auto distortion = [&] (float model) { return distortionAndNoiseDb (settled (model, -24, 100), 400, 48000); };

    CHECK (harmonic (P::transistor, -24, 3) > harmonic (P::transistor, 0, 3) + 4);         // rougher the more it works
    CHECK (harmonic (P::tube, -24, 2) > harmonic (P::transistor, -24, 2) + 10);
    for (float model : { (float) P::optical, (float) P::transistor, (float) P::tube }) CHECK (distortion (P::bus) < distortion (model) - 3);
    for (float model : models) CHECK (harmonic (model, 0, 3, 0) < -85);
}

TEST_CASE ("the fastest attack at the highest ratio is stable", "[dsp][character]")
{
    for (float model : models)
    {
        const auto gains = gainsFor ({ { "model", model }, { "threshold", -40 }, { "ratio", 20 }, { "attack", 0 }, { "release", 100 } }, -50, 0, 0.2, 1, 1.3);
        double wobble = 0;
        for (std::size_t i = 1000; i < 2200; ++i) wobble = std::max (wobble, std::abs (gains[i] - gains[i - 1]));
        INFO (P::models[(std::size_t) model]);
        CHECK (wobble < 0.6);
    }
}

TEST_CASE ("the character compressor hears its sidechain and keeps the image", "[dsp][character]")
{
    auto device = prepared (with ({ { "threshold", -30 }, { "color", 0 } }));
    auto audio = sine (500, 0.05f, 48000, 48000);
    const auto key = sine (100, 0.8f, 48000, 48000);
    run (*device, audio, 512, {}, &key);
    CHECK (levelAt ({ audio.left.end() - 24000, audio.left.end() }, 500, 48000) < -35);

    auto uneven = sine (500, 0.5f, 48000, 48000);
    for (auto& x : uneven.right) x *= 0.1f;
    run (*prepared (with ({ { "threshold", -30 }, { "color", 0 } })), uneven, 512);
    CHECK (levelAt (uneven.left, 500, 48000) - levelAt (uneven.right, 500, 48000) == Approx (20).margin (0.2));
}

TEST_CASE ("automatic makeup brings a usual sound back to its level", "[dsp][character]")
{
    for (float model : models)
        for (float threshold : { -36.0f, -18.0f })
        {
            auto audio = sine (500, dbToGain (-10), 48000, 96000);
            run (*prepared (withDefaults (CharacterDevice::create, { { "model", model }, { "threshold", threshold }, { "color", 0 } })), audio, 512);
            CHECK (levelAt ({ audio.left.end() - 48000, audio.left.end() }, 500, 48000) == Approx (-10).margin (1));
        }
}

TEST_CASE ("the uneven models begin without a click", "[dsp][character]")
{
    Stereo silence (4800);
    run (*prepared (withDefaults (CharacterDevice::create, { { "model", P::tube }, { "color", 100 }, { "threshold", -48 } })), silence, 512);
    for (const float x : silence.left) REQUIRE (std::abs (x) < 1.0e-5f);
}

TEST_CASE ("the character compressor costs little", "[dsp][character]")
{
    const double cost = cpuPercent (*prepared (CharacterDevice::create));
    INFO (cost << " %");
    CHECK (cost < 2);
}
