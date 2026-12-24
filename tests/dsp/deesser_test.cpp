#include "LevelTools.h"
#include "PinnedDevice.h"
#include "dsp/devices/deesser/DeesserDevice.h"
#include "dsp/filter/Svf.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

namespace
{
const Factory create = [] { return std::unique_ptr<Processor> (new DeesserDevice); };
using P = DeesserParameters;

/** Half a second each of a sung vowel, an S from 6 to 9 kHz, and the vowel again. */
Stereo word (float gain)
{
    constexpr std::size_t part = 24000;
    Stereo s (3 * part);
    const auto hiss = noise (1.0f, part, 5);
    Svf low[2], high[2], formants[3];
    const auto lowCut = Svf::Coefficients::highPass (6000, 0.7071, 48000), highCut = Svf::Coefficients::lowPass (9000, 0.7071, 48000);
    const Svf::Coefficients vowel[] { Svf::Coefficients::bandPass (700, 6, 48000), Svf::Coefficients::bandPass (1200, 8, 48000), Svf::Coefficients::bandPass (2700, 10, 48000) };
    double phase = 0;

    for (std::size_t i = 0; i < s.size(); ++i)
    {
        const auto within = std::min (i % part, part - 1 - i % part);
        const double fade = std::min (1.0, (double) within / 480.0);
        double x = 0;
        phase += 180.0 / 48000;
        phase -= std::floor (phase);
        // A pulse train of 25 harmonics, so that nothing lies above 4.5 kHz.
        double pulse = 0;
        for (int h = 1; h <= 25; ++h) pulse += std::cos (twoPi * h * phase) / 25;
        const double sung = formants[0].process (pulse, vowel[0]) + 0.5 * formants[1].process (pulse, vowel[1]) + 0.25 * formants[2].process (pulse, vowel[2]);
        if (i / part == 1)
            x = 0.25 * high[1].process (high[0].process (low[1].process (low[0].process (hiss.left[i % part], lowCut), lowCut), highCut), highCut);
        else
            x = 0.6 * sung;
        s.left[i] = s.right[i] = gain * (float) (x * fade);
    }
    return s;
}

struct Change { double vowel, hiss, vowelAfter; };

Change changeOf (std::initializer_list<Setting> settings, float gain)
{
    const auto input = word (gain);
    auto output = input;
    auto device = preparedWith (create, settings);
    run (*device, output, 512);
    const double late = device->latencySamples() / 48000.0;
    const auto change = [&] (double from, double to) { return rmsDb (output, from + late, to + late) - rmsDb (input, from, to); };
    return { change (0.05, 0.45), change (0.51, 0.99), change (1.05, 1.45) };
}
}

TEST_CASE ("deesser: common checks", "[deesser]")
{
    checkCommon (create);

    for (float mode : { 0.0f, 1.0f, 2.0f })
    {
        INFO ("mode " << mode);
        const Setting settings[] { { "mode", mode }, { "threshold", -24 }, { "range", 12 } };
        checkNoClicks (create, {}, settings);
        checkCommon (pinned (create, { { "mode", mode }, { "threshold", -24.0f }, { "range", 24.0f } }));
    }

    for (float lookahead : { 0.0f, 2.0f, 5.0f })
        checkLatency (*preparedWith (create, { { "lookahead", lookahead }, { "range", 0 } }));
}

TEST_CASE ("deesser: takes the hiss down and leaves words alone, at any level", "[deesser]")
{
    for (float mode : { 0.0f, 1.0f, 2.0f })
        for (float db : { 0.0f, -10.0f, -20.0f, -30.0f })
        {
            const auto change = changeOf ({ { "mode", mode }, { "high", mode == 1.0f ? 12000.0f : 20000.0f } }, dbToGain (db));
            INFO ("mode " << mode << " at " << db << " dB: vowel " << change.vowel << " hiss " << change.hiss << " after " << change.vowelAfter);
            CHECK (std::abs (change.vowel) < 0.3);
            CHECK (std::abs (change.vowelAfter) < 0.3);
            CHECK (change.hiss < -0.9 * 8);
            CHECK (change.hiss > -8.1);
        }

    const auto loud = changeOf ({ { "threshold", -6 } }, 1.0f), quiet = changeOf ({ { "threshold", -6 } }, dbToGain (-30));
    CHECK (loud.hiss == Approx (quiet.hiss).margin (0.5));
}

TEST_CASE ("deesser: is transparent to the last bit between two S sounds", "[deesser]")
{
    const auto input = sine (500, 0.5f, 48000, 48000);
    auto audio = input;
    auto device = prepared (create);
    run (*device, audio, 512);
    const auto expected = delayedBy (input, device->latencySamples());
    CHECK (std::equal (audio.left.begin() + 24000, audio.left.end(), expected.left.begin() + 24000));
}

TEST_CASE ("deesser: leaves the hiss of a quiet room alone", "[deesser]")
{
    auto audio = noise (dbToGain (-75), 48000);
    const double before = rmsDb (audio, 0.5, 1.0);
    run (*preparedWith (create, { { "threshold", -24 } }), audio, 512);
    CHECK (rmsDb (audio, 0.5, 1.0) == Approx (before).margin (0.1));
}

TEST_CASE ("deesser: Listen plays what is missing", "[deesser]")
{
    const auto input = word (0.5f);
    auto device = preparedWith (create, {}), listening = preparedWith (create, { { "listen", 1 } });
    auto output = input, removed = input;
    run (*device, output, 512);
    run (*listening, removed, 512);
    for (std::size_t i = 0; i < output.size(); ++i) output.left[i] += removed.left[i];
    output.right = output.left;
    CHECK (differenceDb (output, delayedBy (input, device->latencySamples())) < -120);
    CHECK (rmsDb (removed, 0.05, 0.45) < -80);
}

TEST_CASE ("deesser: costs little", "[deesser][.cost]")
{
    WARN ("deesser " << 100 * costOf (*preparedWith (create, { { "threshold", -24 } })) << " %");
}

TEST_CASE ("deesser: Spectral takes the whistle out of an S and leaves its breath", "[deesser]")
{
    checkCommon (pinned (create, { { "mode", (float) P::spectral }, { "lookahead", 5.0f } }));

    // The hiss of the word with a tone in it that sticks out.
    auto input = word (1);
    for (std::size_t i = 24000; i < 48000; ++i)
        for (auto* side : { &input.left, &input.right }) (*side)[i] += 0.05f * (float) std::sin (twoPi * 7300.0 * (double) i / 48000);

    auto output = input;
    auto device = preparedWith (create, { { "mode", (float) P::spectral }, { "range", 12 }, { "lookahead", 5 } });
    run (*device, output, 512);
    const auto late = device->latencySamples();
    const auto part = [&] (const Stereo& s, int from) { return std::vector<float> (s.left.begin() + from, s.left.begin() + from + 16384); };
    const auto before = part (input, 28000), after = part (output, 28000 + late);
    const double whistle = levelAt (after, 7300, 48000) - levelAt (before, 7300, 48000);
    INFO ("whistle " << whistle);
    CHECK (whistle < -7);

    // The breath stays within a few dB, and the vowels are untouched.
    CHECK (std::abs (rmsDb (output, 1.05 + late / 48000.0, 1.45 + late / 48000.0) - rmsDb (input, 1.05, 1.45)) < 0.1);
    const auto plain = changeOf ({ { "mode", (float) P::spectral }, { "range", 12 }, { "lookahead", 5 } }, 1);
    INFO ("breath " << plain.hiss);
    CHECK (plain.hiss < 0);
    CHECK (plain.hiss > -6);
}
