#pragma once

#include "dsp/control/Smoother.h"
#include "dsp/core/Random.h"
#include "dsp/devices/tape/TapeParameters.h"
#include "dsp/filter/StereoSection.h"

namespace daw::dsp::tape
{
/** What a worn medium adds by itself: hiss, the crackle of dust, and the rumble of a motor. */
class WearNoise
{
public:
    static constexpr double fadeSeconds = 1.2;          // to fall by 60 dB after the sound has stopped

    void prepare (double sampleRate);
    void reset (const Values&);
    void set (const Values&);

    /** Adds the noise. The sound, as it came in, decides whether it may be heard. */
    void add (const float* const* sound, float* left, float* right, int numSamples);

    bool isOn() const;

private:
    double nextClick();

    double sampleRate = 48000;
    LinearSmoother hissLevel, crackleLevel, rumbleLevel, always;
    float crackleAmount = 0;
    Random random { 5 };
    double turn = 0;                                    // of the record, 0 to 1
    std::array<double, 4> scratches {};                 // where on the turn
    std::array<double, 4> scratchLevels {};
    StereoSection hissHigh, hissLow, dust, motor;
    StereoSection::Coefficients highShape, lowShape, dustShape, motorShape;
    double presence = 0, rise = 1, fall = 1, holdSamples = 0;
    int held = 0;
};
}
