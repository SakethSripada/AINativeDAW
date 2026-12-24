#include "EffectMeasurements.h"
#include "ReverbAnalysis.h"
#include "dsp/core/Math.h"
#include "dsp/devices/reverb/ReverbDevice.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;

namespace
{
constexpr std::string_view modes[] { "room", "hall", "plate", "ambient" };

std::unique_ptr<Processor> shimmering (std::vector<Preset> settings, int blockSize = 512)
{
    settings.insert (settings.begin(), { { "mix", 100 }, { "early", 0 }, { "shimmer", 100 }, { "predelay", 0 } });
    return prepared (withDefaults (ReverbDevice::create, std::move (settings)), { 48000, blockSize });
}

std::vector<float> last (const std::vector<float>& x, std::size_t count)    { return { x.end() - (std::ptrdiff_t) count, x.end() }; }
double decibelsOf (std::span<const float> x)                                { return 20 * std::log10 (std::max (1.0e-9, rms (x))); }

/** The level of a tone and what is a little beside it, where a tail that drifts puts it. */
double around (const std::vector<float>& x, double hz)
{
    double power = 0;
    for (double beside = -6; beside <= 6; beside += 0.5) power += std::pow (10.0, levelAt (x, hz + beside, 48000) * 0.1);
    return 10 * std::log10 (power);
}
}

TEST_CASE ("a shimmering reverb passes the common checks", "[dsp][reverb][shimmer]")
{
    checkCommon (withDefaults (ReverbDevice::create, { { "shimmer", 70 }, { "shimmerPitch", 2 }, { "decay", 4 } }));
}

TEST_CASE ("shimmer adds each interval above the sound", "[dsp][reverb][shimmer]")
{
    for (auto [interval, ratio] : { std::pair { 0.0f, 2.0 }, { 1.0f, 1.4983 }, { 3.0f, 4.0 }, { 4.0f, 0.5 } })
    {
        const auto play = [&, interval = interval] (float amount)
        {
            auto audio = sine (440, 0.25f, 48000, 48000 * 6);
            run (*shimmering ({ { "shimmer", amount }, { "shimmerPitch", interval }, { "decay", 4 } }), audio, 512);
            return last (audio.left, 96000);
        };

        const auto without = play (0), with = play (80);
        INFO ("ratio " << ratio << ": " << around (with, 440) << " dB at the tone, " << around (with, 440 * ratio) << " dB moved, " << around (without, 440 * ratio) << " without");
        CHECK (around (with, 440 * ratio) > around (without, 440 * ratio) + 30);
        CHECK (around (with, 440 * ratio) > around (with, 440) - 20);

        // The moved copies are clean: little falls between them.
        CHECK (around (with, 440 * 1.23) < around (with, 440 * ratio) - 22);
    }
}

TEST_CASE ("shimmer never runs away and dies when the sound stops", "[dsp][reverb][shimmer]")
{
    for (float mode = 0; mode < 4; ++mode)
        for (float interval : { 0.0f, 1.0f, 4.0f })
            for (float decay : { 0.3f, 5.0f, 30.0f })
            {
                auto device = shimmering ({ { "mode", mode }, { "shimmerPitch", interval }, { "decay", decay }, { "shimmerTone", 16000 }, { "highDecay", 1 }, { "lowDecay", 3 }, { "lowCut", 20 } });
                auto plain = shimmering ({ { "mode", mode }, { "shimmer", 0 }, { "decay", decay }, { "highDecay", 1 }, { "lowDecay", 3 }, { "lowCut", 20 } });
                auto loud = noise (0.5f, 48000 * 12), same = loud;
                run (*device, loud, 512);
                run (*plain, same, 512);
                const double level = decibelsOf (last (loud.left, 48000)), usual = decibelsOf (last (same.left, 48000));
                INFO (modes[(int) mode] << ", interval " << interval << ", " << decay << " s: " << level << " dB, " << usual << " without");
                CHECK (level < usual + 9);

                Stereo silence ((std::size_t) (48000 * std::min (12.0f, 2 + decay)));
                run (*device, silence, 512);
                CHECK (decibelsOf (last (silence.left, 24000)) < level - std::min (12.0f, 5 * (2 + std::min (10.0f, decay)) / decay));
            }
}

TEST_CASE ("shimmer stays tame in small and large spaces", "[dsp][reverb][shimmer]")
{
    for (float mode = 0; mode < 4; ++mode)
        for (float size : { 25.0f, 50.0f, 200.0f })
            for (float decay : { 0.5f, 2.0f })
            {
                auto device = shimmering ({ { "mode", mode }, { "size", size }, { "shimmerPitch", 1 }, { "decay", decay }, { "shimmerTone", 16000 }, { "highDecay", 1 }, { "lowCut", 20 }, { "highCut", 20000 } });
                auto plain = shimmering ({ { "mode", mode }, { "size", size }, { "shimmer", 0 }, { "decay", decay }, { "highDecay", 1 }, { "lowCut", 20 }, { "highCut", 20000 } });
                auto loud = noise (0.5f, 48000 * 8), same = loud;
                run (*device, loud, 512);
                run (*plain, same, 512);
                const double level = decibelsOf (last (loud.left, 48000)), usual = decibelsOf (last (same.left, 48000));
                Stereo silence (48000 * 12);
                run (*device, silence, 512);
                INFO (modes[(int) mode] << " at " << size << " %, " << decay << " s: " << level << " dB, " << usual << " without, " << decibelsOf (last (silence.left, 4800)) << " later");
                CHECK (level < usual + 9);
                CHECK (decibelsOf (last (silence.left, 4800)) < level - 40);
            }
}

TEST_CASE ("no single frequency rings in a shimmering tail", "[dsp][reverb][shimmer]")
{
    // Noise that stops leaves chance peaks of 12 dB in any tail. Shimmer may not add much to that.
    constexpr std::size_t window = 65536;
    const auto peaks = [] (float mode, float amount)
    {
        double sum = 0;
        for (unsigned seed : { 1u, 2u, 3u })
        {
            auto audio = noise (0.25f, 48000 * 5, seed);
            std::fill (audio.left.begin() + 48000 * 3, audio.left.end(), 0.0f);
            std::fill (audio.right.begin() + 48000 * 3, audio.right.end(), 0.0f);
            run (*shimmering ({ { "mode", mode }, { "decay", 4 }, { "highDecay", 1 }, { "shimmer", amount } }), audio, 512);
            sum += strongestResonanceDb (last (audio.left, window), last (audio.right, window), 48000);
        }
        return sum / 3;
    };

    for (float mode : { 1.0f, 2.0f, 3.0f })
    {
        const double without = peaks (mode, 0), with = peaks (mode, 80);
        INFO (modes[(int) mode] << ": " << with << " dB, " << without << " without");
        CHECK (with < without + 2);
    }
}

TEST_CASE ("a frozen shimmering tail holds its level", "[dsp][reverb][shimmer]")
{
    auto device = shimmering ({ { "decay", 6 } });
    auto start = noise (0.25f, 96000);
    run (*device, start, 512);
    set (*device, "freeze", 1);
    auto held = noise (0.25f, 48000 * 20);
    run (*device, held, 512);
    const std::vector<float> early (held.left.begin() + 48000, held.left.begin() + 96000);
    CHECK (std::abs (decibelsOf (early) - decibelsOf (last (held.left, 48000))) < 1);
}
