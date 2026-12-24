#pragma once

#include "Spectrum.h"
#include "SynthTests.h"
#include "dsp/devices/fm/FmDevice.h"

/** Playing the FM synth. */
namespace daw::dsp::test
{
inline std::unique_ptr<Processor> makeFm()     { return std::make_unique<FmDevice>(); }

inline std::unique_ptr<Processor> fmSynth (std::initializer_list<Setting> settings, double rate = 48000)
{
    auto device = prepared (makeFm, { rate, 512 });
    for (auto& s : settings) set (*device, s.id, s.value);
    device->reset();
    return device;
}

/** One held note, without its first 4096 samples. */
inline Spectrum fmSpectrum (std::initializer_list<Setting> settings, float note, double rate = 48000)
{
    auto device = fmSynth (settings, rate);
    return Spectrum (play (*device, 4096 + 65536, std::array { on (0, 1, note) }).left, rate, 4096);
}

/** The level that a knob needs for a depth of modulation, in radians. */
inline float amountFor (double radians)        { return (float) (100 * std::sqrt (radians / (2 * twoPi))); }
inline float feedbackFor (double radians)      { return (float) (100 * std::sqrt (radians / (0.5 * twoPi))); }

/** The Bessel function of the first kind, which gives the sidebands of phase modulation. */
inline double besselJ (int order, double x)
{
    constexpr int steps = 2000;
    double sum = 0;
    for (int i = 0; i < steps; ++i)
    {
        const double t = pi * (i + 0.5) / steps;
        sum += std::cos (order * t - x * std::sin (t));
    }
    return sum / steps;
}
}
