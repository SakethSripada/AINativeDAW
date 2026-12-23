#pragma once

#include "dsp/control/Smoother.h"

namespace daw::dsp
{
/** The last stage of an effect with no latency: mix, output gain and bypass, all without
    clicks. A settled bypass returns the dry signal bit for bit. */
class DryWet
{
public:
    void prepare (double sampleRate)
    {
        mix.prepare (sampleRate, 0.02);
        gain.prepare (sampleRate, 0.02);
        active.prepare (sampleRate, 0.01);
    }

    void reset()
    {
        for (auto* s : { &mix, &gain, &active })
            s->snap (s->targetValue());
    }

    void setMixPercent (float percent)      { mix.setTarget (percent * 0.01f); }
    void setOutputDb (float db)             { gain.setTarget (dbToGain (db)); }
    void setBypassed (bool bypassed)        { active.setTarget (bypassed ? 0.0f : 1.0f); }

    /** Replaces the wet pair with the finished output. */
    void process (float dryLeft, float dryRight, float& left, float& right)
    {
        const float m = mix.next(), g = gain.next(), a = active.next();
        const float wetGain = m * g * a, dryGain = (1.0f - m) * g * a + (1.0f - a);
        left = dryLeft * dryGain + left * wetGain;
        right = dryRight * dryGain + right * wetGain;
    }

private:
    LinearSmoother mix, gain, active;
};
}
