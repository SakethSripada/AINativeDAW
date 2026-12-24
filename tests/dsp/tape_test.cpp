#include "EffectMeasurements.h"
#include "ReverbAnalysis.h"
#include "dsp/core/Math.h"
#include "dsp/devices/tape/TapeDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

namespace
{
constexpr float reel = 0, cassette = 1, record = 2;

/** Without the motor and the noises, so that what is left can be measured. */
Factory still (std::vector<Preset> settings = {})
{
    settings.insert (settings.begin(), { { "wow", 0 }, { "flutter", 0 }, { "bump", 0 } });
    return withDefaults (TapeDevice::create, std::move (settings));
}

std::vector<float> toneThrough (std::vector<Preset> settings, double hz, float amplitude, double rate = 48000)
{
    auto device = prepared (still (std::move (settings)), { rate, 512 });
    auto audio = sine (hz, amplitude, rate, (std::size_t) (2 * rate));
    run (*device, audio, 512);
    return { audio.left.begin() + (std::ptrdiff_t) rate, audio.left.end() };
}

/** What only the noises add, for a tone that opens them. */
Stereo noiseOf (std::vector<Preset> settings, double seconds, double rate = 48000)
{
    auto quiet = settings;
    for (auto& s : quiet) if (s.parameterId == "hiss" || s.parameterId == "crackle" || s.parameterId == "rumble") s.value = 0;
    auto with = sine (300, 0.1f, rate, (std::size_t) (seconds * rate)), without = with;
    run (*prepared (still (settings), { rate, 512 }), with, 512);
    run (*prepared (still (quiet), { rate, 512 }), without, 512);
    for (std::size_t i = 0; i < with.size(); ++i) { with.left[i] -= without.left[i]; with.right[i] -= without.right[i]; }
    return with;
}

double decibelsOf (std::span<const float> x)    { return 20 * std::log10 (std::max (1.0e-9, rms (x))); }
}

TEST_CASE ("tape passes the common checks", "[dsp][tape]")
{
    checkCommon (TapeDevice::create);
    checkCommon (withDefaults (TapeDevice::create, { { "medium", record }, { "crackle", 60 }, { "hiss", 50 }, { "rumble", 40 }, { "dropouts", 50 }, { "wow", 80 }, { "bias", -60 } }));
}

TEST_CASE ("nothing about tape clicks", "[dsp][tape]")
{
    checkNoClicks (TapeDevice::create, std::array<std::string_view, 3> { "crackle", "hiss", "rumble" });
}

TEST_CASE ("tape reports its latency", "[dsp][tape]")
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        auto device = prepared (still ({ { "speed", 0 }, { "drive", -12 } }), { rate, 512 });
        checkLatency (*device);
        CHECK (device->latencySamples() < 0.008 * rate);
    }
}

TEST_CASE ("tape adds odd harmonics and a record even ones", "[dsp][tape]")
{
    const auto harmonic = [] (float medium, float drive, int n) { const auto x = toneThrough ({ { "medium", medium }, { "drive", drive } }, 200, 0.25f); return levelAt (x, 200 * n, 48000) - levelAt (x, 200, 48000); };

    CHECK (harmonic (reel, 12, 3) > -35);
    CHECK (harmonic (reel, 12, 2) < -90);
    CHECK (harmonic (reel, 0, 3) < harmonic (reel, 12, 3) - 15);
    CHECK (harmonic (record, 6, 2) > -35);
    CHECK (harmonic (cassette, 6, 2) < harmonic (record, 6, 2) - 6);
}

TEST_CASE ("more drive keeps the level of a tone", "[dsp][tape]")
{
    for (float medium : { reel, cassette, record })
        for (float drive : { -12.0f, 0.0f, 12.0f, 24.0f })
        {
            const double level = levelAt (toneThrough ({ { "medium", medium }, { "drive", drive } }, 400, 0.25f), 400, 48000) + 12.04;
            INFO ("medium " << medium << ", " << drive << " dB: " << level);
            CHECK (std::abs (level) < 2.6);
        }
}

TEST_CASE ("quiet sound sticks when the bias is too low", "[dsp][tape]")
{
    const auto distortion = [] (float bias, float amplitude) { return distortionAndNoiseDb (toneThrough ({ { "bias", bias }, { "drive", 0 } }, 400, amplitude), 400, 48000); };
    CHECK (distortion (-80, 0.05f) > distortion (0, 0.05f) + 20);

    const auto highs = [] (float bias) { return levelAt (toneThrough ({ { "bias", bias }, { "drive", -6 } }, 10000, 0.02f), 10000, 48000); };
    CHECK (highs (80) < highs (0) - 3);
}

TEST_CASE ("slow tape loses highs and saturates them first", "[dsp][tape]")
{
    const auto level = [] (float speed, double hz, float amplitude) { return levelAt (toneThrough ({ { "speed", speed } }, hz, amplitude), hz, 48000) - gainToDb (amplitude); };

    CHECK (level (0, 10000, 0.01f) > -1.5);
    CHECK (level (4, 10000, 0.01f) < -4);
    CHECK (level (4, 8000, 0.5f) - level (4, 8000, 0.01f) < level (4, 300, 0.5f) - level (4, 300, 0.01f) - 3);
}

TEST_CASE ("the drawing of the tone is the tone", "[dsp][tape]")
{
    for (float speed : { 0.0f, 2.0f, 4.0f })
        for (float bump : { 0.0f, 100.0f })
        {
            auto device = prepared (still ({ { "speed", speed }, { "bump", bump }, { "drive", -12 } }));
            tape::Values values;
            for (std::size_t i = 0; i < values.size(); ++i) values[i] = tape::table[i].defaultValue;
            values[tape::speed] = speed;
            values[tape::bump] = bump;

            for (double hz : { 40.0, 100.0, 1000.0, 6000.0, 12000.0, 16000.0 })
            {
                INFO ("speed " << speed << ", bump " << bump << ", " << hz << " Hz");
                CHECK (responseDb (*device, hz, 48000) == Approx (tape::Magnetics::responseDb (values, hz) - tape::Magnetics::responseDb (values, 700) + responseDb (*device, 700, 48000)).margin (hz < 10000 ? 0.8 : 1.5));
            }
        }
}

TEST_CASE ("tape has next to no aliases", "[dsp][tape]")
{
    for (float medium : { reel, record })
    {
        // Harmonics of 7 kHz end at 21 kHz. Whatever is elsewhere has folded back.
        const auto x = toneThrough ({ { "medium", medium }, { "drive", 18 }, { "speed", 0 } }, 7000, 0.5f);
        double worst = -200;
        for (double hz = 500; hz < 20000; hz += 1000) worst = std::max (worst, levelAt (x, hz, 48000));
        INFO ("medium " << medium << ": " << worst << " dB");
        CHECK (worst < -75);
    }
}

TEST_CASE ("wow and flutter bend the pitch as far as they say", "[dsp][tape]")
{
    const auto pitches = [] (std::vector<Preset> settings)
    {
        settings.insert (settings.begin(), { { "wow", 0 }, { "flutter", 0 } });
        auto audio = sine (1000, 0.2f, 48000, 48000 * 12);
        run (*prepared (withDefaults (TapeDevice::create, settings)), audio, 512);

        std::vector<double> cents;
        double last = 0;
        for (std::size_t i = 48000; i < audio.size(); ++i)
            if (audio.left[i - 1] < 0 && audio.left[i] >= 0)
            {
                const double at = (double) i - audio.left[i] / (double) (audio.left[i] - audio.left[i - 1]);
                if (last > 0) cents.push_back (1200 * std::log2 (48 / (at - last)));
                last = at;
            }
        return cents;
    };

    const auto widest = [] (const std::vector<double>& x) { double most = 0; for (double v : x) most = std::max (most, std::abs (v)); return most; };
    CHECK (widest (pitches ({})) < 0.1);
    for (float medium : { reel, cassette, record })
    {
        const double wow = widest (pitches ({ { "medium", medium }, { "wow", 100 } })), flutter = widest (pitches ({ { "medium", medium }, { "flutter", 100 } })), some = widest (pitches ({ { "medium", medium }, { "wow", 10 } }));
        INFO ("medium " << medium << ": wow " << wow << ", flutter " << flutter << ", a little " << some);
        CHECK ((wow > 14 && wow < 32));
        CHECK ((flutter > 5 && flutter < 22));
        CHECK (some < 2);
    }
}

TEST_CASE ("dropouts dull the sound and give it back", "[dsp][tape]")
{
    auto audio = noise (0.2f, 48000 * 12), whole = audio;
    run (*prepared (still ({ { "dropouts", 100 } })), audio, 512);
    run (*prepared (still()), whole, 512);

    int numDull = 0, numSame = 0;
    for (std::size_t i = 4800; i + 480 < audio.size(); i += 480)
    {
        const double change = decibelsOf (std::span (audio.left).subspan (i, 480)) - decibelsOf (std::span (whole.left).subspan (i, 480));
        numDull += change < -6;
        numSame += std::abs (change) < 0.01;
        CHECK (change < 0.5);
    }
    CHECK (numDull > 30);
    CHECK (numSame > 400);
}

TEST_CASE ("noises are as loud at every rate and stop with the sound", "[dsp][tape]")
{
    for (const auto* kind : { "hiss", "rumble" })
    {
        const auto level = [&] (double rate)
        {
            const auto x = noiseOf ({ { kind, 80 } }, 3, rate);
            double power = 0;
            const double center = std::string_view (kind) == "hiss" ? 5000 : 38;
            for (double hz = center * 0.8; hz < center * 1.2; hz *= 1.004) power += std::pow (10.0, levelAt (x.left, hz, rate) * 0.1);
            return 10 * std::log10 (power);
        };
        const double usual = level (48000);
        INFO (kind << " " << usual);
        CHECK (level (96000) == Approx (usual).margin (1.5));
    }

    auto device = prepared (still ({ { "hiss", 100 }, { "crackle", 100 }, { "rumble", 100 } }));
    auto audio = sine (300, 0.1f, 48000, 48000 * 6);
    std::fill (audio.left.begin() + 96000, audio.left.end(), 0.0f);
    std::fill (audio.right.begin() + 96000, audio.right.end(), 0.0f);
    run (*device, audio, 512);
    CHECK (decibelsOf (std::span (audio.left).subspan (100000, 9600)) > -45);
    CHECK (decibelsOf (std::span (audio.left).last (24000)) < -100);

    Stereo silence (48000);
    run (*prepared (still ({ { "hiss", 100 }, { "noiseFades", 0 } })), silence, 512);
    CHECK (decibelsOf (std::span (silence.left).last (24000)) > -45);
}

TEST_CASE ("crackle is as loud at every rate", "[dsp][tape]")
{
    const auto level = [] (double rate) { return decibelsOf (noiseOf ({ { "medium", record }, { "crackle", 100 } }, 20, rate).left); };
    CHECK (level (192000) == Approx (level (48000)).margin (1.5));
}

TEST_CASE ("changing the medium doesn't jerk the pitch", "[dsp][tape]")
{
    auto device = prepared (withDefaults (TapeDevice::create, { { "medium", cassette }, { "wow", 100 }, { "flutter", 0 } }));
    for (float medium : { record, reel, cassette, record })
    {
        auto audio = sine (300, 0.5f, 48000, 24000);
        run (*device, audio, 512);
        set (*device, "medium", medium);
        auto after = sine (300, 0.5f, 48000, 4800);
        run (*device, after, 512);
        float before = 0, step = 0;
        for (std::size_t i = 12000; i < audio.size(); ++i) before = std::max (before, std::abs (audio.left[i] - audio.left[i - 1]));
        for (std::size_t i = 1; i < after.size(); ++i) step = std::max (step, std::abs (after.left[i] - after.left[i - 1]));
        CHECK (step < before * 1.5f);
    }
}

TEST_CASE ("half the mix of a still tape keeps the highs", "[dsp][tape]")
{
    const auto at = [] (float mix, double hz) { auto device = prepared (still ({ { "speed", 0 }, { "drive", -12 }, { "mix", mix } })); return responseDb (*device, hz, 48000); };
    for (double hz : { 10000.0, 15000.0 }) CHECK (at (50, hz) == Approx (0.5 * at (100, hz)).margin (1));
}

TEST_CASE ("more crackle means more and louder clicks", "[dsp][tape]")
{
    const auto count = [] (float amount)
    {
        const auto x = noiseOf ({ { "medium", record }, { "crackle", amount } }, 8);
        int clicks = 0;
        for (std::size_t i = 1; i < x.size(); ++i) if (std::abs (x.left[i]) > 0.003f && std::abs (x.left[i - 1]) <= 0.003f) ++clicks;
        return clicks;
    };
    const int some = count (40), many = count (100);
    INFO (some << ", " << many);
    CHECK (some > 3);
    CHECK (many > 3 * some);
}

TEST_CASE ("a silent record makes no sound of its own", "[dsp][tape]")
{
    Stereo silence (4800);
    run (*prepared (withDefaults (TapeDevice::create, { { "medium", record }, { "drive", 24 } })), silence, 512);
    for (const float x : silence.left) REQUIRE (std::abs (x) < 1.0e-5f);
}

TEST_CASE ("tape survives mono and costs little", "[dsp][tape]")
{
    auto audio = noise (0.2f, 96000);
    audio.right = audio.left;
    run (*prepared (withDefaults (TapeDevice::create, { { "wow", 60 }, { "flutter", 60 } })), audio, 512);
    CHECK (correlation (audio.left, audio.right) > 0.999);
    const double cost = cpuPercent (*prepared (withDefaults (TapeDevice::create, { { "crackle", 50 }, { "hiss", 50 }, { "rumble", 50 }, { "dropouts", 50 } })));
    INFO (cost << " %");
    CHECK (cost < 2.5);
}
