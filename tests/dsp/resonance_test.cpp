#include "EffectMeasurements.h"
#include "ReverbAnalysis.h"
#include "dsp/core/Math.h"
#include "dsp/devices/resonance/ResonanceDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

namespace
{
/** Noise with a loud ring in it. */
Stereo ringing (double hz, float level = 0.1f, std::size_t length = 144000)
{
    auto audio = noise (0.1f, length);
    const auto tone = sine (hz, level, 48000, length);
    for (std::size_t i = 0; i < length; ++i) { audio.left[i] += tone.left[i]; audio.right[i] += tone.right[i]; }
    return audio;
}

std::vector<float> settled (const Stereo& audio)    { return { audio.left.end() - 48000, audio.left.end() }; }

double cutAt (double hz, std::vector<Preset> settings, const Stereo* key = nullptr)
{
    const auto input = ringing (hz);
    auto output = input;
    run (*prepared (withDefaults (ResonanceDevice::create, std::move (settings))), output, 512, {}, key);
    return levelAt (settled (input), hz, 48000) - levelAt (settled (output), hz, 48000);
}
}

TEST_CASE ("the resonance suppressor passes the common checks", "[dsp][resonance]")
{
    checkCommon (ResonanceDevice::create);
    checkCommon (withDefaults (ResonanceDevice::create, { { "depth", 100 }, { "tolerance", 0 }, { "detail", 2 }, { "focus", 80 }, { "removed", 1 } }));
    checkNoClicks (ResonanceDevice::create);
}

TEST_CASE ("rings are turned down by depth, up to the most", "[dsp][resonance]")
{
    const double some = cutAt (3000, { { "depth", 30 } }), more = cutAt (3000, { { "depth", 100 } }), limited = cutAt (3000, { { "depth", 100 }, { "maxCut", 3 } });
    INFO (some << ", " << more << ", " << limited);
    CHECK (some > 2);
    CHECK (more > some + 4);
    CHECK (limited == Approx (3).margin (0.3));
    CHECK (std::abs (cutAt (3000, { { "depth", 0 } })) < 0.01);
}

TEST_CASE ("the edges and the focus decide where it works", "[dsp][resonance]")
{
    CHECK (std::abs (cutAt (1000, { { "depth", 80 }, { "lowEdge", 2000 } })) < 0.1);
    CHECK (std::abs (cutAt (8000, { { "depth", 80 }, { "highEdge", 4000 } })) < 0.1);
    const double usual = cutAt (3500, { { "depth", 40 } });
    CHECK (cutAt (3500, { { "depth", 40 }, { "focus", 100 } }) > usual + 2);
    CHECK (std::abs (cutAt (3500, { { "depth", 40 }, { "focus", -100 } })) < 0.3);
}

TEST_CASE ("what is removed and what is left add up to the sound", "[dsp][resonance]")
{
    const auto input = ringing (2500);
    auto left = input, removed = input;
    run (*prepared (withDefaults (ResonanceDevice::create, { { "depth", 80 } })), left, 512);
    run (*prepared (withDefaults (ResonanceDevice::create, { { "depth", 80 }, { "removed", 1 } })), removed, 512);
    float worst = 0;
    for (std::size_t i = 0; i < input.size(); ++i) worst = std::max (worst, std::abs (left.left[i] + removed.left[i] - input.left[i]));
    CHECK (worst < 1.0e-5f);
    CHECK (levelAt (settled (removed), 2500, 48000) > levelAt (settled (removed), 900, 48000) + 20);
}

TEST_CASE ("another track can make room for itself", "[dsp][resonance]")
{
    auto audio = noise (0.1f, 144000), untouched = audio;
    const auto key = ringing (1500, 0.3f);
    run (*prepared (withDefaults (ResonanceDevice::create, { { "depth", 100 } })), audio, 512, {}, &key);
    run (*prepared (withDefaults (ResonanceDevice::create, { { "depth", 100 } })), untouched, 512);

    const auto level = [] (const Stereo& s, double hz)
    {
        const auto x = settled (s);
        double power = 0;
        for (double at = hz * 0.98; at < hz * 1.02; at += 1) power += std::pow (10.0, levelAt (x, at, 48000) * 0.1);
        return 10 * std::log10 (power);
    };
    CHECK (level (untouched, 1500) - level (audio, 1500) > 6);
    CHECK (level (untouched, 5000) - level (audio, 5000) < 1.5);
}

TEST_CASE ("the drawing says what is taken away", "[dsp][resonance]")
{
    auto audio = ringing (2000);
    auto device = ResonanceDevice::create();
    device->prepare ({ 48000, 512 });
    run (*device, audio, 512);
    const auto& shown = dynamic_cast<ResonanceDevice&> (*device);

    int strongest = 0;
    for (int i = 0; i < SpectrumAnalyzer::numBins; ++i) if (shown.reduction (i) > shown.reduction (strongest)) strongest = i;
    CHECK (SpectrumAnalyzer::frequencyOf (strongest) == Approx (2000).epsilon (0.07));
    CHECK (shown.meterValue (0) == shown.reduction (strongest));
}

TEST_CASE ("fine cuts between the lines of the drawing are shown whole", "[dsp][resonance]")
{
    for (double hz : { 3726.0, 6640.0 })
    {
        auto device = prepared (withDefaults (ResonanceDevice::create, { { "depth", 100 }, { "detail", 2 } }));
        auto audio = ringing (hz);
        const auto input = audio;
        run (*device, audio, 512);
        const double cut = levelAt (settled (input), hz, 48000) - levelAt (settled (audio), hz, 48000);
        CHECK (device->meterValue (0) == Approx (cut).margin (2));
    }
}

TEST_CASE ("what is removed is heard whatever the mix", "[dsp][resonance]")
{
    auto one = ringing (2500), other = one;
    run (*prepared (withDefaults (ResonanceDevice::create, { { "depth", 80 }, { "removed", 1 } })), one, 512);
    run (*prepared (withDefaults (ResonanceDevice::create, { { "depth", 80 }, { "removed", 1 }, { "mix", 30 } })), other, 512);
    CHECK (one.left == other.left);
}

TEST_CASE ("the resonance suppressor costs little and has no delay", "[dsp][resonance]")
{
    auto device = prepared (ResonanceDevice::create);
    CHECK (device->latencySamples() == 0);
    const double cost = cpuPercent (*device);
    INFO (cost << " %");
    CHECK (cost < 9);                           // below 3 when nothing else runs, and three times that on a slow machine that is busy
}
