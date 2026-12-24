#pragma once

#include "dsp/Processor.h"
#include "dsp/control/Meter.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace daw::dsp
{
/** The peaks of what goes into a device and of what comes out of it, for a device that is not built on EffectFrame. */
class LevelMeters
{
public:
    static constexpr std::array<MeterInfo, 2> table {{ { "inputLevel", "Input Level", Unit::decibels }, { "outputLevel", "Output Level", Unit::decibels } }};

    void prepare (double sampleRate)                    { for (auto& p : peaks) p.prepare (sampleRate); }
    void reset()                                        { for (auto& p : peaks) p.reset(); }
    void measureInput (const Block& b)                  { peaks[0].update (peakOf (b), b.numSamples); }
    void measureOutput (const Block& b)                 { peaks[1].update (peakOf (b), b.numSamples); }
    float decibels (std::size_t index) const            { return gainToDb (peaks[index].value()); }

private:
    std::array<PeakMeter, 2> peaks;

    static float peakOf (const Block& b)
    {
        float peak = 0;
        for (int i = 0; i < b.numSamples; ++i) peak = std::max ({ peak, std::abs (b.left[i]), std::abs (b.right[i]) });
        return peak;
    }
};
}
