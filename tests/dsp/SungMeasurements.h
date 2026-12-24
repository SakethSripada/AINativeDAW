#pragma once

#include "SyntheticSinger.h"
#include "dsp/pitch/VoicePitchTracker.h"
#include <catch2/catch_test_macros.hpp>
#include <complex>
#include <ctime>

/** What the tests of vocal effects measure. */
namespace daw::dsp::test
{
/** Plays a sound through and takes the latency away, so that times agree with those of the input. */
inline Stereo inTime (Processor& device, const Stereo& input, std::span<const NoteEvent> notes = {}, const Stereo* sidechain = nullptr)
{
    const auto late = (std::size_t) device.latencySamples();
    const auto longer = [&] (const Stereo& from)
    {
        Stereo to (input.size() + late);
        std::copy_n (from.left.begin(), input.size(), to.left.begin());
        std::copy_n (from.right.begin(), input.size(), to.right.begin());
        return to;
    };

    auto audio = longer (input);
    const auto keys = sidechain != nullptr ? longer (*sidechain) : Stereo (0);
    run (device, audio, 512, notes, sidechain != nullptr ? &keys : nullptr);
    audio.left.erase (audio.left.begin(), audio.left.begin() + (long) late);
    audio.right.erase (audio.right.begin(), audio.right.begin() + (long) late);
    return audio;
}

/** Pitches in semitones between two times in seconds. Leaves out places without a clear one. */
inline std::vector<double> pitchesOf (const std::vector<float>& audio, double rate, double from, double to)
{
    VoicePitchTracker tracker;
    tracker.prepare (rate, { 65, 1300 });
    std::vector<double> found;

    for (auto x : audio)
        if (tracker.push (x))
            if (const auto& r = tracker.reading(); r.isVoiced && r.time >= from * rate && r.time < to * rate)
                found.push_back (69.0 + 12.0 * std::log2 (rate / r.period / 440.0));

    REQUIRE_FALSE (found.empty());
    return found;
}

inline double meanOf (const std::vector<double>& x)
{
    double sum = 0;
    for (double y : x) sum += y;
    return sum / (double) x.size();
}

/** The distance between the 2nd and the 98th of a hundred. */
inline double rangeOf (std::vector<double> x)
{
    std::sort (x.begin(), x.end());
    return x[x.size() * 98 / 100] - x[x.size() * 2 / 100];
}

/** The levels in dB of the harmonics up to 4 kHz in the middle of a held note. */
inline std::vector<double> harmonicsOf (const std::vector<float>& audio, double hertz, double rate)
{
    const std::vector<float> middle (audio.begin() + (long) (0.4 * rate), audio.begin() + (long) (1.1 * rate));
    std::vector<double> levels;
    for (int h = 1; h * hertz < 4000; ++h) levels.push_back (levelAt (middle, h * hertz, rate));
    return levels;
}

/** By which factor the resonances of a voice lie higher than those of another at the same pitch. */
inline double vowelShift (const std::vector<float>& audio, const std::vector<float>& reference, double hertz, double rate)
{
    const auto ours = harmonicsOf (audio, hertz, rate), theirs = harmonicsOf (reference, hertz, rate);
    double best = 1, smallest = 1.0e9;

    for (double factor = 0.6; factor < 1.65; factor *= 1.002)
    {
        double sum = 0, squares = 0, count = 0;
        for (std::size_t h = 1; h <= ours.size(); ++h)
        {
            const double at = (double) h / factor;
            const auto below = (std::size_t) at;
            if (below < 1 || below + 1 > theirs.size() || (double) h * hertz > 3500 * std::min (1.0, factor)) continue;
            const double there = std::lerp (theirs[below - 1], theirs[std::min (below, theirs.size() - 1)], at - (double) below), off = ours[h - 1] - there;
            sum += off;
            squares += off * off;
            ++count;
        }
        const double spread = squares / count - (sum / count) * (sum / count);
        if (spread < smallest) { smallest = spread; best = factor; }
    }

    return best;
}

inline double powerOf (std::span<const float> x)
{
    double sum = 1.0e-12;
    for (float y : x) sum += (double) y * y;
    return sum;
}

inline double levelChange (const std::vector<float>& before, const std::vector<float>& after)
{
    return 10.0 * std::log10 (powerOf (after) / powerOf (before));
}

/** The largest change of level over any 20 ms that aren't quiet. */
inline double worstDip (const std::vector<float>& before, const std::vector<float>& after, double rate)
{
    const auto length = (std::size_t) (0.02 * rate);
    double worst = 0;
    for (std::size_t n = 0; n + length <= before.size(); n += length)
    {
        const double x = powerOf (std::span (before).subspan (n, length)), y = powerOf (std::span (after).subspan (n, length));
        if (x / (double) length < 1.0e-3) continue;
        if (const double change = 10.0 * std::log10 (y / x); std::abs (change) > std::abs (worst)) worst = change;
    }
    return worst;
}

/** The largest second difference, which a click makes much larger. */
inline double roughness (const std::vector<float>& x)
{
    double worst = 0;
    for (std::size_t n = 2; n < x.size(); ++n) worst = std::max (worst, (double) std::abs (x[n] - 2 * x[n - 1] + x[n - 2]));
    return worst;
}

/** Per cent of one core, for a sound that keeps the device busy. */
inline double cpuPercentOf (Processor& device, const Stereo& audio, double rate, std::span<const NoteEvent> notes = {})
{
    double best = 1.0e9;
    for (int round = 0; round < 5; ++round)
    {
        auto copy = audio;
        const auto start = std::clock();
        run (device, copy, 512, notes);
        best = std::min (best, 100.0 * (double) (std::clock() - start) / CLOCKS_PER_SEC / ((double) audio.size() / rate));
    }
    return best;
}
}
