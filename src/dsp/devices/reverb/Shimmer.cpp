#include "Shimmer.h"
#include <utility>

namespace daw::dsp::reverb
{
namespace
{
/** Long enough to hold several waves of a low chord. The seams between grains go through the reverb and are lost there. */
constexpr double grainSeconds = 0.12;}

void Shimmer::prepare (double sampleRate)
{
    // Grains of different lengths never change over at the same time.
    shifters[0].prepare (sampleRate, grainSeconds);
    shifters[1].prepare (sampleRate, grainSeconds * 0.83);
    tone.prepare (sampleRate);
    tone.setLowCut (120, true);
    level.prepare (sampleRate, 0.1);
    second.prepare (sampleRate, 0.1);
    reset();
}

void Shimmer::reset()
{
    for (auto& s : shifters) s.reset();
    for (auto& s : saturators) s.reset();
    tone.reset();
    level.snap (level.targetValue());
    second.snap (second.targetValue());
    wasOn = isOn();
}

void Shimmer::setAmount (float amount, double tailPower)
{
    level.setTarget (amount * (float) std::sqrt (mostReturned / std::max (tailPower, 0.02)));
}

void Shimmer::setInterval (Interval interval)
{
    constexpr std::array<float, 5> semitones { 12, 7, 12, 24, -12 };
    shifters[0].setSemitones (semitones[(std::size_t) interval]);
    shifters[1].setSemitones (7);
    second.setTarget (interval == Interval::both ? 1.0f : 0.0f);
}

void Shimmer::process (const float* left, const float* right, StereoGrid& toReturn, GridSpan span)
{
    if (! isOn())
    {
        std::fill_n (toReturn.left.begin() + span.offset, span.count, 0.0f);
        std::fill_n (toReturn.right.begin() + span.offset, span.count, 0.0f);
        wasOn = false;
        return;
    }

    if (! std::exchange (wasOn, true))
    {
        for (auto& s : shifters) s.reset();
        tone.reset();
    }

    for (int n = 0; n < span.count; ++n)
    {
        auto [l, r] = shifters[0].process (left[n], right[n]);

        if (second.isMoving() || second.targetValue() > 0)
        {
            const float share = second.next(), rest = std::sqrt (1.0f - 0.5f * share), own = std::sqrt (0.5f * share);
            const auto other = shifters[1].process (left[n], right[n]);
            l = rest * l + own * other.left;
            r = rest * r + own * other.right;
        }

        tone.process (l, r);
        const float gain = level.next();
        const auto at = (std::size_t) (span.offset + n);
        toReturn.left[at] = saturators[0].process (gain * l, 0);
        toReturn.right[at] = saturators[1].process (gain * r, 0);
    }
}
}
