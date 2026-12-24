#include "LiveShifter.h"
#include "dsp/grain/Grains.h"

namespace daw::dsp
{
namespace
{
constexpr double mostSemitones = 24, longestFade = 0.005;
}

int LiveShifter::latency (const VoicePitchTracker& tracker)
{
    // Half a period is what jumping needs, and the rest lets the readings arrive nearly in time.
    return (int) std::ceil (0.75 * tracker.longestPeriod()) + LiveRecording::reach + stepLength;
}

void LiveShifter::prepare (double rate, int latencySamples)
{
    sampleRate = rate;
    delay = latencySamples;
    reset();
}

void LiveShifter::reset()
{
    ahead = leaving = 0;
    ratio = 1;
    cutoff = leavingCutoff = 0;
    within = 0;
    faded = 1;
}

void LiveShifter::jump (const LiveRecording& input, double by, double length)
{
    leaving = ahead;
    leavingCutoff = cutoff;
    ahead += by;
    cutoff = ratio == 1.0 ? 0 : input.speedFor (ratio);
    faded = 0;
    fadeStep = 1.0 / std::max (1.0, length);
}

void LiveShifter::beginStep (const LiveRecording& input, const PitchHistory& history, double semitones, double time)
{
    const bool isFading = faded < 1.0;

    if (history.isEmpty()) return;
    const auto entry = history.at (time + ahead);

    if (! entry.isVoiced)
    {
        ratio = 1;
        if (! isFading && (ahead != 0.0 || cutoff != 0)) jump (input, -ahead, longestFade * sampleRate);
        return;
    }

    const double shift = std::clamp (entry.shift + semitones, -mostSemitones, mostSemitones);
    ratio = shift == 0.0 ? 1.0 : std::exp2 (shift / 12.0);
    if (isFading) return;

    // While it fades, the reader that leaves may only move on by half a period.
    const double period = std::exp2 (entry.octaves), speed = std::abs (ratio - 1.0);
    const double length = std::min ({ 0.5 * period, longestFade * sampleRate, 0.5 * period / std::max (1.0e-6, speed) });
    const double nearest = delay - LiveRecording::reach - stepLength * speed - std::max (0.0, ratio - 1.0) * length;

    if (ratio > 1.0 && ahead > std::min (0.5 * period, nearest))  jump (input, -period, length);
    else if (ratio < 1.0 && ahead < -0.5 * period)                 jump (input, period, length);
    else if (cutoff != 0 && ratio <= 1.0)                          jump (input, 0.0, length);
}

void LiveShifter::render (const LiveRecording& input, const PitchHistory& history, double semitones, double time, int numSamples, float* left, float* right)
{
    for (int n = 0; n < numSamples; ++n)
    {
        if (within == 0) beginStep (input, history, semitones, time + n);
        within = (within + 1) % stepLength;

        auto frame = input.readFinely (time + n + ahead, cutoff);

        if (faded < 1.0)
        {
            const auto old = input.readFinely (time + n + leaving, leavingCutoff);
            faded = std::min (1.0, faded + fadeStep);
            const float level = GrainWindow::ramp ((float) faded);
            frame.left = old.left + (frame.left - old.left) * level;
            frame.right = old.right + (frame.right - old.right) * level;
            leaving += ratio - 1.0;
        }

        left[n] = frame.left;
        right[n] = frame.right;
        ahead += ratio - 1.0;
    }
}
}
