#include "DeviceTests.h"
#include "EffectMeasurements.h"
#include "dsp/core/Math.h"
#include "dsp/devices/graindelay/GrainDelayDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

namespace
{
Factory with (std::vector<Preset> settings)     { return withDefaults (GrainDelayDevice::create, std::move (settings)); }

double levelBetween (const Stereo& s, double from, double to)
{
    double sum = 0;
    const auto first = (std::size_t) (from * 48000), last = (std::size_t) (to * 48000);
    for (std::size_t i = first; i < last; ++i) sum += (double) (s.left[i] * s.left[i] + s.right[i] * s.right[i]) / 2;
    return 10 * std::log10 (sum / (double) (last - first) + 1.0e-20);
}
}

TEST_CASE ("grain delay passes the common checks", "[dsp][graindelay]")
{
    checkCommon (GrainDelayDevice::create);
    checkCommon (with ({ { "mix", 100 }, { "feedback", 100 }, { "grainRate", 100 }, { "grainSize", 500 }, { "pitchSpread", 12 }, { "backward", 50 }, { "scatter", 500 } }));
    checkCommon (with ({ { "mix", 50 }, { "freeze", 1 } }));
}

TEST_CASE ("no setting of the grain delay clicks", "[dsp][graindelay]")
{
    checkNoClicks (with ({ { "mix", 100 } }));
}

TEST_CASE ("grains come after the delay, and again with feedback", "[dsp][graindelay]")
{
    Stereo hit (48000 * 3);
    const auto burst = noise (0.5f, 2400);
    std::copy (burst.left.begin(), burst.left.end(), hit.left.begin());
    std::copy (burst.right.begin(), burst.right.end(), hit.right.begin());
    auto audio = hit;
    run (*prepared (with ({ { "mix", 100 }, { "sync", 0 }, { "time", 500 }, { "scatter", 0 }, { "grainSize", 100 }, { "grainRate", 50 }, { "feedback", 50 } })), audio, 512);
    CHECK (levelBetween (audio, 0.0, 0.45) < -100);
    CHECK (levelBetween (audio, 0.5, 0.56) > -26);
    CHECK (levelBetween (audio, 0.75, 0.95) < -60);
    CHECK (levelBetween (audio, 1.0, 1.08) == Approx (levelBetween (audio, 0.5, 0.58) - 7).margin (4));

    // In the song's time an eighth at 120 BPM is a quarter of a second.
    CHECK (GrainDelayDevice::delayFor (true, 0, 10, 120) == Approx (0.25));
    CHECK (GrainDelayDevice::delayFor (true, 0, 22, 60) == Approx (4));
    CHECK (GrainDelayDevice::delayFor (true, 0, 22, 40) == Approx (3));
}

TEST_CASE ("freeze goes on for as long as it is on, at one level", "[dsp][graindelay]")
{
    auto device = prepared (with ({ { "mix", 100 }, { "feedback", 0 }, { "grainRate", 40 }, { "grainSize", 300 } }));
    auto before = noise (0.3f, 96000);
    run (*device, before, 512);
    set (*device, "freeze", 1);
    Stereo held (48000 * 12);
    run (*device, held, 512);
    const double early = levelBetween (held, 1, 3), late = levelBetween (held, 9, 12);
    CHECK (early > levelBetween (before, 1, 2) - 4);
    CHECK (late == Approx (early).margin (1.5));

    set (*device, "freeze", 0);
    Stereo after (48000 * 4);
    run (*device, after, 512);
    CHECK (levelBetween (after, 2, 4) < -80);
}

TEST_CASE ("the pitch of the grains is what it says", "[dsp][graindelay]")
{
    auto audio = sine (500, 0.3f, 48000, 48000 * 4);
    run (*prepared (with ({ { "mix", 100 }, { "feedback", 0 }, { "pitch", 12 }, { "grainSize", 400 }, { "highCut", 20000 } })), audio, 512);
    const std::vector<float> part (audio.left.begin() + 48000 * 2, audio.left.end());
    CHECK (levelAt (part, 1000, 48000) > levelAt (part, 500, 48000) + 30);
}

TEST_CASE ("no feedback of the grain delay runs away", "[dsp][graindelay]")
{
    for (float pitch : { -12.0f, 0.0f, 7.0f })
    {
        INFO ("pitch " << pitch);
        auto audio = noise (1.0f, 48000 * 30);
        run (*prepared (with ({ { "mix", 100 }, { "feedback", 110 }, { "pitch", pitch }, { "sync", 0 }, { "time", 60 }, { "grainRate", 100 }, { "grainSize", 400 }, { "scatter", 300 }, { "lowCut", 20 }, { "highCut", 20000 } })), audio, 512);
        float peak = 0;
        for (float x : audio.left) peak = std::max (peak, std::isfinite (x) ? std::abs (x) : 1.0e9f);
        INFO ("peak " << peak);
        CHECK (peak < 16.0f);
    }
}

TEST_CASE ("feedback below 100 % dies away, also in the lows", "[dsp][graindelay]")
{
    for (float size : { 300.0f, 1000.0f })
        for (float scatter : { 0.0f, 5.0f, 60.0f })
        {
            INFO ("size " << size << ", scatter " << scatter);
            Stereo audio (48000 * 30);
            const auto start = noise (0.1f, 96000);
            std::copy (start.left.begin(), start.left.end(), audio.left.begin());
            std::copy (start.right.begin(), start.right.end(), audio.right.begin());
            run (*prepared (with ({ { "mix", 100 }, { "feedback", 80 }, { "grainSize", size }, { "scatter", scatter }, { "lowCut", 20 } })), audio, 512);
            CHECK (levelBetween (audio, 28, 30) < -50);
        }
}

TEST_CASE ("a frozen recording goes on without a click", "[dsp][graindelay]")
{
    auto device = prepared (with ({ { "mix", 100 }, { "feedback", 0 }, { "scatter", 0 } }));
    auto audio = sine (200, 0.5f, 48000, 48000 * 4);
    const auto play = [&] (int from, int to)
    {
        for (int at = from; at < to; at += 480)
        {
            Block block { audio.left.data() + at, audio.right.data() + at, std::min (480, to - at) };
            device->process (block);
        }
    };
    play (0, 48000);
    set (*device, "freeze", 1);
    play (48000, 78061);
    set (*device, "freeze", 0);
    play (78061, 48000 * 4);
    float worst = 0;
    for (std::size_t i = 48000; i < audio.size(); ++i) worst = std::max (worst, std::abs (audio.left[i] - 3 * audio.left[i - 1] + 3 * audio.left[i - 2] - audio.left[i - 3]));
    CHECK (worst < 0.002f);
}

TEST_CASE ("cost of the grain delay", "[graindelay][.cost]")
{
    auto device = prepared (with ({ { "grainRate", 100 }, { "grainSize", 600 } }));
    WARN (cpuPercent (*device) << " %");
}

TEST_CASE ("the grain delay says where each grain really begins", "[dsp][graindelay]")
{
    const auto started = [] (float pitch)
    {
        GrainDelayDevice device;
        for (auto [index, value] : { std::pair { GrainDelayDevice::sync, 0.0f }, { GrainDelayDevice::time, 100.0f }, { GrainDelayDevice::scatter, 0.0f }, { GrainDelayDevice::grainSize, 400.0f },
                                     { GrainDelayDevice::grainRate, 10.0f }, { GrainDelayDevice::pitch, pitch } })
            device.setParameter (index, value);
        device.prepare ({});
        auto& tap = device.grainTap();
        tap.setActive (true);
        auto audio = noise (0.3f, 48000);
        run (device, audio, 512);
        std::vector<AudioTap::Frame> frames (GrainDelayDevice::framesPerGrain * 64);
        frames.resize (tap.take (frames));
        return frames;
    };

    // At its own pitch a grain is cut out right at the delay.
    const auto plain = started (0);
    REQUIRE (plain.size() >= 9 * GrainDelayDevice::framesPerGrain);
    CHECK (plain.size() % GrainDelayDevice::framesPerGrain == 0);
    CHECK (plain[0].left == Approx (0).margin (0.001));
    CHECK (plain[1].left == Approx (0.4));

    // An octave up it reads its length ahead, so it has to begin that much earlier.
    const auto high = started (12);
    REQUIRE (high.size() >= 3);
    CHECK (high[0].left == Approx (0.3).margin (0.01));
    CHECK (high[0].right == 12);
}
