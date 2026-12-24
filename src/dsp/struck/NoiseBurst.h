#pragma once

#include "dsp/core/Math.h"
#include "dsp/core/Random.h"

namespace daw::dsp::struck
{
/** The short noise of something that hits, brushes or stops something else: noise within a band that
    rises within a millisecond and dies away. */
class NoiseBurst
{
public:
    void start (double hz, double seconds, float level, double sampleRate, std::uint64_t seed)
    {
        random = Random (seed);
        const double top = std::min (hz, 0.4 * sampleRate);
        share = (float) (1.0 - std::exp (-twoPi * top / sampleRate));
        lowShare = (float) (1.0 - std::exp (-twoPi * 0.25 * top / sampleRate));
        fall = (float) std::exp (-6.9078 / (std::max (0.001, seconds) * sampleRate));
        rise = (float) (1.0 - std::exp (-1.0 / (0.0004 * sampleRate)));

        // A narrower band of the same noise is quieter.
        goal = level * (float) std::sqrt (sampleRate / (6.0 * top));
        opening = 0;
        low = lower = 0;
    }

    void stop()                         { goal = 0; }
    bool isActive() const               { return goal > 1.0e-6f; }

    float next()
    {
        opening += (1.0f - opening) * rise;
        goal *= fall;
        low += (random.bipolar() - low) * share;
        lower += (low - lower) * lowShare;
        return (low - lower) * goal * opening;
    }

private:
    Random random;
    float share = 1, lowShare = 1, fall = 0, rise = 1, goal = 0, opening = 0, low = 0, lower = 0;
};
}
