#include "DrumLoop.h"
#include "ReverbAnalysis.h"
#include "SampleTests.h"
#include "StretchTests.h"
#include "SyntheticSong.h"
#include "dsp/stretch/PartSplitter.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;

namespace
{
std::vector<double> asAttacks (const std::vector<std::int64_t>& hits)       { return { hits.begin(), hits.end() }; }

/** How loud it is just before an attack beside the attack itself, in dB. Low for a sharp one. */
double before (const std::vector<float>& x, double hit, double rate)
{
    return 10.0 * std::log10 (energy (x, hit - 0.012 * rate, hit - 0.002 * rate) / 10.0 / (energy (x, hit, hit + 0.01 * rate) / 10.0));
}

}

TEST_CASE ("a time map goes both ways, and keeps the speed around attacks", "[dsp][stretch]")
{
    const TimeMap map ({ { 0, 0 }, { 200, 100 }, { 300, 300 } });
    CHECK (map.inputAt (100) == Catch::Approx (50));
    CHECK (map.inputAt (250) == Catch::Approx (200));
    CHECK (map.outputAt (200) == Catch::Approx (250));
    CHECK (map.inputAt (-20) == Catch::Approx (-10));
    CHECK (map.outputAt (500) == Catch::Approx (400));

    // One part of it with an attack that is kept, and then back to where the map goes.
    const TimeMap longer ({ { 0, 0 }, { 20000, 10000 } });
    const auto kept = longer.between (1000, 3000, 400);
    CHECK (kept.inputAt (1900) == Catch::Approx (900));
    CHECK (kept.inputAt (2399) == Catch::Approx (1399));
    CHECK (kept.outputAt (3000) == Catch::Approx (6000));
    CHECK (kept.inputAt (9000) == Catch::Approx (4500));
    for (double out = 1; out < 20000; ++out) REQUIRE (kept.inputAt (out) > kept.inputAt (out - 1));
}

TEST_CASE ("tones and hits add up to the recording and are told apart", "[dsp][stretch]")
{
    const auto song = SyntheticSong::make ({ .bars = 2 });
    const auto tune = SyntheticSong::make ({ .hasDrums = false, .bars = 2 }), beat = SyntheticSong::make ({ .hasMusic = false, .bars = 2 });
    const auto split = [&] (const std::vector<float>& audio)
    {
        InMemory recording ({ audio }, song.sampleRate);
        PartSplitter splitter (recording);
        std::pair<std::vector<float>, std::vector<float>> parts { audio, audio };
        float* const tones[] = { parts.first.data() };
        float* const hits[] = { parts.second.data() };
        splitter.hits().read (0, (int) audio.size(), hits);
        splitter.tones().read (0, (int) audio.size(), tones);
        return parts;
    };

    const auto [tones, hits] = split (song.audio);
    float worst = 0;
    for (std::size_t i = 0; i < tones.size(); ++i) worst = std::max (worst, std::abs (tones[i] + hits[i] - song.audio[i]));
    CHECK (worst < 1.0e-4f);

    const auto share = [&] (const std::vector<float>& audio) { const auto [t, h] = split (audio); return energy (h, 0, 1e9) / (energy (h, 0, 1e9) + energy (t, 0, 1e9)); };
    INFO ("hits in a tune " << share (tune.audio) << ", in a beat " << share (beat.audio));
    CHECK (share (tune.audio) < 0.08);
    CHECK (share (beat.audio) > 0.3);
}

TEST_CASE ("nothing changes where there is nothing to stretch", "[dsp][stretch]")
{
    const auto material = GENERATE (Material::drums, Material::voice, Material::song);
    const auto loop = DrumLoop::make (2);
    const auto result = stretched ({ loop.audio }, loop.sampleRate, material, {}, asAttacks (loop.hits))[0];
    float worst = 0;
    std::size_t place = 0;
    for (std::size_t i = 0; i < result.size(); ++i)
        if (const float off = std::abs (result[i] - loop.audio[i]); off > worst) { worst = off; place = i; }
    INFO ("material " << (int) material << ", at sample " << place);
    CHECK (worst < (material == Material::voice ? 1.0e-4f : 0.04f));        // hits fade into each other
}

TEST_CASE ("stretched drums keep their attacks", "[dsp][stretch]")
{
    const double longer = GENERATE (0.67, 0.8, 0.95, 1.1, 1.25, 1.6, 2.0);
    const auto material = GENERATE (Material::drums, Material::song);

    for (unsigned seed : { 3u, 4u, 7u })
    {
        const auto loop = DrumLoop::make (seed);
        const double rate = loop.sampleRate;
        const auto result = stretched ({ loop.audio }, rate, material, { longer }, asAttacks (loop.hits))[0];
        double worst = -100, sumLouder = 0, sumMatch = 0;
        int hits = 0;

        for (std::size_t i = 1; i < loop.hits.size(); ++i)
        {
            const double hit = (double) loop.hits[i], place = hit * longer;
            const double was = before (loop.audio, hit, rate);
            if (was > -12 || hit + 0.03 * rate > (double) loop.audio.size() || place + 0.03 * rate > (double) result.size()) continue;      // something else is still ringing
            ++hits;
            const double louder = before (result, place, rate) - std::max (was, -30.0);       // less than that isn't heard
            worst = std::max (worst, louder);
            sumLouder += louder;

            // The first 15 ms are the recording's own.
            const auto n = (std::size_t) (0.015 * rate);
            sumMatch += correlation (std::span (loop.audio).subspan ((std::size_t) hit, n), std::span (result).subspan ((std::size_t) std::llround (place), n));
        }

        const double level = levelDb (result) - levelDb (loop.audio);
        INFO ((material == Material::drums ? "drums" : "song") << " " << longer << " times as long, loop " << seed << ": louder before attacks by " << sumLouder / hits << " dB and " << worst << " at most, match " << sumMatch / hits << ", level " << level << ", hits " << hits);
        CHECK (hits >= 5);
        CHECK (worst < (material == Material::drums ? 2 : 12));
        CHECK (sumLouder / hits < (material == Material::drums ? 1 : 3));
        CHECK (sumMatch / hits > (material == Material::drums ? 0.98 : 0.7));
        CHECK (std::abs (level) < 1.2);
    }
}

TEST_CASE ("a stretched chord keeps its pitch, its level and its stereo", "[dsp][stretch]")
{
    const double longer = GENERATE (0.7, 0.93, 1.3, 2.0), semitones = GENERATE (-5.0, 0.0, 3.0);
    constexpr double rate = 48000;
    const std::array<double, 4> notes { 110, 277.18, 329.63, 880 };
    std::vector<std::vector<float>> audio (2, std::vector<float> (96000));
    for (std::size_t i = 0; i < 96000; ++i)
        for (std::size_t n = 0; n < notes.size(); ++n)
        {
            const double x = 0.15 * std::sin (twoPi * notes[n] * (double) i / rate);
            audio[0][i] += (float) (x * (n % 2 == 0 ? 1.0 : 0.3));
            audio[1][i] += (float) (x * (n % 2 == 0 ? 0.3 : 1.0));
        }

    const auto result = stretched (audio, rate, Material::song, { longer, semitones });
    const auto middle = [&] (int c) { const auto& x = result[(std::size_t) c]; return std::span (x).subspan (x.size() / 4, x.size() / 2); };
    const Spectrum left (std::vector<float> (middle (0).begin(), middle (0).end()), rate), right (std::vector<float> (middle (1).begin(), middle (1).end()), rate);

    for (std::size_t n = 0; n < notes.size(); ++n)
    {
        const double wanted = notes[n] * std::exp2 (semitones / 12.0);
        INFO (longer << " times as long, " << semitones << " semitones, " << notes[n] << " Hz");
        CHECK (std::abs (centsBetween (measureHz (middle (n % 2 == 0 ? 0 : 1), rate, wanted), wanted)) < 1.0);
        const double loud = 20 * std::log10 (0.15), l = left.levelDb (wanted), r = right.levelDb (wanted);
        CHECK (std::abs ((n % 2 == 0 ? l : r) - loud) < 1.5);
        CHECK (std::abs (std::abs (l - r) - 20 * std::log10 (1 / 0.3)) < 0.5);
    }
}

TEST_CASE ("what is in the middle is told from what is at the sides", "[dsp][stretch]")
{
    // One tone in the middle, one on the left, one on the right.
    constexpr double rate = 48000;
    std::vector<std::vector<float>> audio (2, std::vector<float> (48000));
    const auto tone = [] (double hz, std::size_t i) { return (float) (0.2 * std::sin (twoPi * hz * (double) i / rate)); };
    for (std::size_t i = 0; i < 48000; ++i)
    {
        audio[0][i] = tone (440, i) + tone (1000, i);
        audio[1][i] = tone (440, i) + tone (3000, i);
    }

    InMemory recording (audio, rate);
    CenterSplitter splitter (recording);
    auto center = audio, sides = audio;
    float* const c[] = { center[0].data(), center[1].data() };
    float* const s[] = { sides[0].data(), sides[1].data() };
    splitter.center().read (0, 48000, c);
    splitter.sides().read (0, 48000, s);

    const auto level = [] (const std::vector<float>& x, double hz) { return Spectrum ({ x.begin() + 8000, x.begin() + 40768 }, rate).levelDb (hz) - 20 * std::log10 (0.2); };
    CHECK (std::abs (level (center[0], 440)) < 0.5);
    CHECK (level (center[0], 1000) < -40);
    CHECK (level (center[1], 3000) < -40);
    CHECK (level (sides[0], 440) < -25);
    CHECK (std::abs (level (sides[0], 1000)) < 0.5);
    CHECK (level (sides[1], 1000) < -40);
    for (std::size_t i = 0; i < 48000; i += 7) REQUIRE (std::abs (center[0][i] + sides[0][i] - audio[0][i]) < 1.0e-4f);
}
