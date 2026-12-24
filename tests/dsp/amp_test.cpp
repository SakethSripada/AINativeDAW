#include "EffectMeasurements.h"
#include "ReverbAnalysis.h"
#include "dsp/core/Math.h"
#include "dsp/devices/amp/AmpDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

namespace
{
constexpr auto numModels = (int) amp::Model::numModels;

/** Without a cabinet, and offline, where every change is heard at once. */
std::vector<float> bare (std::vector<Preset> settings, double hz, float amplitude, double rate = 48000)
{
    settings.insert (settings.begin(), { "cabinet", 0 });
    auto device = prepared (withDefaults (AmpDevice::create, std::move (settings)), { rate, 512, true });
    auto audio = sine (hz, amplitude, rate, (std::size_t) (2 * rate));
    run (*device, audio, 512);
    return { audio.left.begin() + (std::ptrdiff_t) rate, audio.left.end() };
}

double loudness (std::span<const float> x)      { return 20 * std::log10 (std::max (1.0e-9, rms (x))); }
}

TEST_CASE ("every amplifier passes the common checks", "[dsp][amp]")
{
    for (int model = 0; model < numModels; ++model)
        checkCommon (withDefaults (AmpDevice::create, { { "model", (float) model }, { "gain", 80 }, { "bright", 1 }, { "room", 30 } }));
}

TEST_CASE ("nothing about the amplifier clicks", "[dsp][amp]")
{
    checkNoClicks (AmpDevice::create);
    checkNoClicks (withDefaults (AmpDevice::create, { { "model", 3 } }), std::array<std::string_view, 1> { "gate" });
}

TEST_CASE ("the tone controls do what the network of parts does", "[dsp][amp]")
{
    // Worked out by solving the circuit's currents, with all pots in the middle and the bass pot at a quarter.
    const amp::ToneParts parts { 250e3, 1e6, 25e3, 56e3, 250e-12, 20e-9, 20e-9 };
    const auto stack = amp::ToneStack::analogFor (parts, 0.5, 0.5, 1 + std::log (0.25) / 3.4);
    for (auto [hz, db] : { std::pair { 80.0, -3.0 }, { 200.0, -5.9 }, { 500.0, -11.3 }, { 1000.0, -11.6 }, { 3000.0, -6.6 } })
        CHECK (amp::ToneStack::gainDb (stack, hz) == Approx (db).margin (0.1));

    amp::ToneStack filter;
    filter.set (stack, 192000);
    for (double hz : { 80.0, 500.0, 3000.0 })
    {
        filter.reset();
        double most = 0;
        for (int i = 0; i < 96000; ++i)
        {
            const double y = filter.process (Double2 (std::sin (twoPi * hz * i / 192000))).first();
            if (i > 48000) most = std::max (most, std::abs (y));
        }
        CHECK (20 * std::log10 (most) == Approx (amp::ToneStack::gainDb (stack, hz)).margin (0.05));
    }
}

TEST_CASE ("more gain and hotter models distort more at about the same loudness", "[dsp][amp]")
{
    double before = -200;
    for (int model = 0; model < 4; ++model)
    {
        const auto play = [&] (float gain) { return bare ({ { "model", (float) model }, { "gain", gain }, { "sag", 0 } }, 400, 0.2f); };
        const auto low = play (10), high = play (90);
        const double distortion = distortionAndNoiseDb (play (50), 400, 48000);
        INFO (amp::modelNames[(std::size_t) model] << ": " << distortion << " dB, loudness " << loudness (low) << " and " << loudness (high));
        CHECK (distortionAndNoiseDb (high, 400, 48000) > distortionAndNoiseDb (low, 400, 48000) + (model < 2 ? 6 : 0.5));
        CHECK (distortion > before);
        CHECK (std::abs (loudness (high) - loudness (low)) < 5);
        CHECK (std::abs (loudness (play (50)) + 17) < 5);
        before = distortion;
    }
}

TEST_CASE ("high gain sustains: quiet notes come close to loud ones", "[dsp][amp]")
{
    const auto spread = [] (float model) { return loudness (bare ({ { "model", model } }, 300, 0.3f)) - loudness (bare ({ { "model", model } }, 300, 0.01f)); };
    const double clean = spread (0), hot = spread (3);
    INFO (clean << " dB, " << hot << " dB");
    CHECK (clean > 20);
    CHECK (hot < 8);
}

TEST_CASE ("the amplifiers have next to no aliases", "[dsp][amp]")
{
    for (int model = 0; model < numModels; ++model)
        for (double rate : { 48000.0, 96000.0 })
        {
            // Harmonics of 3 kHz lie at multiples of it. What is between them has folded back.
            const auto x = bare ({ { "model", (float) model }, { "gain", 100 }, { "master", 100 }, { "treble", 100 } }, 3000, 0.4f, rate);
            double worst = -200, loudest = levelAt (x, 3000, rate);
            for (double hz = 500; hz < 12000; hz += 500) if (std::fmod (hz, 3000) != 0) worst = std::max (worst, levelAt (x, hz, rate));
            INFO (amp::modelNames[(std::size_t) model] << " at " << rate << ": " << worst - loudest << " dB");
            CHECK (worst - loudest < -65);
        }
}

TEST_CASE ("every cabinet cuts the fizz and the mud", "[dsp][amp]")
{
    for (std::size_t cabinet = 1; cabinet <= CabinetBody::numCabinets; ++cabinet)
        for (double position : { 0.0, 1.0 })
        {
            const CabinetBody body { (int) cabinet, position };
            const auto at = [&] (double hz) { return CabinetBody::gainDb (body, hz); };
            INFO (CabinetBody::names[cabinet] << " at " << position);
            CHECK (at (12000) < at (1000) - 24);
            CHECK (at (25) < at (150) - 8);
        }

    const auto brightness = [] (float position)
    {
        auto device = prepared (withDefaults (AmpDevice::create, { { "model", 0 }, { "gain", 0 }, { "micPosition", position } }), { 48000, 512, true });
        return responseDb (*device, 4000, 48000) - responseDb (*device, 400, 48000);
    };
    CHECK (brightness (0) > brightness (100) + 5);
}

TEST_CASE ("cabinets are as loud as no cabinet and survive mono when spread", "[dsp][amp]")
{
    const auto play = [] (std::vector<Preset> settings)
    {
        auto audio = noise (0.05f, 96000);
        audio.right = audio.left;
        run (*prepared (withDefaults (AmpDevice::create, std::move (settings)), { 48000, 512, true }), audio, 512);
        return audio;
    };

    for (std::size_t cabinet = 1; cabinet <= CabinetBody::numCabinets; ++cabinet)
    {
        const auto x = play ({ { "cabinet", (float) cabinet }, { "spread", 100 } });
        std::vector<float> mono (x.size());
        for (std::size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (x.left[i] + x.right[i]);
        INFO (CabinetBody::names[cabinet]);
        CHECK (loudness (mono) > 0.5 * (loudness (x.left) + loudness (x.right)) - 1.5);
        CHECK (correlation (x.left, x.right) < 0.999);
        CHECK (std::abs (loudness (x.left) - loudness (x.right)) < 4.5);         // of white noise, which shows the difference in highs most
    }

    const auto together = play ({ { "spread", 0 } });
    CHECK (correlation (together.left, together.right) > 0.99999);
}

TEST_CASE ("the gate closes on noise and opens for notes", "[dsp][amp]")
{
    auto device = prepared (withDefaults (AmpDevice::create, { { "model", 3 }, { "gain", 90 }, { "gate", 60 } }), { 48000, 512, true });
    auto audio = noise (0.001f, 144000);
    const auto note = sine (220, 0.2f, 48000, 144000);
    for (std::size_t i = 48000; i < 96000; ++i) { audio.left[i] += note.left[i]; audio.right[i] += note.right[i]; }
    run (*device, audio, 512);
    CHECK (loudness (std::span (audio.left).subspan (36000, 9600)) < -90);
    CHECK (loudness (std::span (audio.left).subspan (60000, 9600)) > -30);
    CHECK (loudness (std::span (audio.left).last (9600)) < -80);
}

TEST_CASE ("a silent amplifier is silent and reports its delay", "[dsp][amp]")
{
    for (int model = 0; model < numModels; ++model)
    {
        Stereo silence (9600);
        run (*prepared (withDefaults (AmpDevice::create, { { "model", (float) model }, { "gain", 100 } })), silence, 512);
        for (const float x : silence.left) REQUIRE (std::abs (x) < 1.0e-5f);
    }
    CHECK (prepared (AmpDevice::create)->latencySamples() < 12);
}

TEST_CASE ("the amplifier costs a few percent of a core", "[dsp][amp]")
{
    const double cost = cpuPercent (*prepared (withDefaults (AmpDevice::create, { { "model", 3 }, { "room", 50 } })));
    INFO (cost << " %");
    CHECK (cost < 12);                                          // about 5 when nothing else runs
}

TEST_CASE ("a model that is changed for a moment comes back", "[dsp][amp]")
{
    for (int gap : { 0, 64, 512, 4800 })
    {
        auto device = prepared (withDefaults (AmpDevice::create, { { "cabinet", 0 } }), { 48000, 512, true });
        auto audio = sine (220, 0.2f, 48000, 24000), between = sine (220, 0.2f, 48000, (std::size_t) gap), after = audio;
        run (*device, audio, 64);
        set (*device, "model", 3);
        run (*device, between, 64);
        set (*device, "model", 1);
        run (*device, after, 64);
        INFO ("after " << gap << " samples");
        CHECK (loudness (std::span (after.left).last (4800)) == Approx (loudness (std::span (audio.left).last (4800))).margin (0.5));
    }
}

TEST_CASE ("without a cabinet the amplifier sounds the same at every rate, and the right way up", "[dsp][amp]")
{
    for (int model = 0; model < numModels; ++model)
        for (double rate : { 44100.0, 96000.0, 192000.0 })
        {
            const auto level = [&] (double at, double hz)
            {
                auto device = prepared (withDefaults (AmpDevice::create, { { "model", (float) model }, { "gain", 20 }, { "cabinet", 0 } }), { at, 512, true });
                auto audio = sine (hz, 0.02f, at, (std::size_t) at);
                run (*device, audio, 512);
                return levelAt ({ audio.left.begin() + (std::ptrdiff_t) (at / 2), audio.left.end() }, hz, at);
            };
            INFO (amp::modelNames[(std::size_t) model] << " at " << rate);
            for (double hz : { 200.0, 5000.0, 15000.0 }) CHECK (level (rate, hz) == Approx (level (48000, hz)).margin (0.8));
        }

    for (int model = 0; model < numModels; ++model)
    {
        const auto play = [&] (float mix)
        {
            auto device = prepared (withDefaults (AmpDevice::create, { { "model", (float) model }, { "gain", 20 }, { "cabinet", 0 }, { "mix", mix } }), { 48000, 512, true });
            return responseDb (*device, 440, 48000);
        };
        INFO (amp::modelNames[(std::size_t) model]);
        CHECK (play (50) > std::min (0.0, play (100)) - 2);
    }
}

TEST_CASE ("the gate doesn't chatter on noise near its threshold", "[dsp][amp]")
{
    for (float db : { -72.0f, -68.0f, -64.0f, -60.0f, -56.0f })
    {
        auto device = prepared (withDefaults (AmpDevice::create, { { "model", 3 }, { "gate", 50 }, { "cabinet", 0 } }), { 48000, 512, true });
        auto audio = noise (dbToGain (db), 48000 * 6);
        run (*device, audio, 512);
        int changes = 0;
        bool isOpen = true;
        for (std::size_t i = 48000; i + 480 < audio.size(); i += 480)
        {
            const double level = loudness (std::span (audio.left).subspan (i, 480));
            if (const bool now = level > -70; std::exchange (isOpen, now) != now) ++changes;
        }
        INFO (db << " dB");
        CHECK (changes <= 2);
    }
}
