#include "dsp/synth/OscillatorKernel.h"
#include "dsp/core/CpuFeatures.h"
#include "dsp/core/Math.h"
#include "dsp/synth/OscillatorKernelLoop.h"

namespace daw::dsp
{
float warpShape (Warp warp, float amount, double harmonicsBelowLimit)
{
    // A bend of b gives a sine harmonics that fall off as b^n. Where few fit below the limit,
    // a gentler bend keeps the ones that would fold back under -90 dB.
    const auto bend = [&]
    {
        const float speed = 1.3862944f * amount;                // the bend is (k - 1) / (k + 1) for a speed of k = 16^amount
        return std::min (std::tanh (speed), (float) std::exp (-12.5 / harmonicsBelowLimit));
    };

    // Reading the table many times faster than the note takes all of its sound up with it. On high notes
    // that would be out of hearing, so there it stops where the table repeats at 8 to 10 kHz.
    const auto faster = [&] (float ratio)
    {
        return std::min (ratio, std::max (1.0f, (float) (harmonicsBelowLimit / 8.0)));
    };

    switch (warp)
    {
        case Warp::sync:        return faster (std::exp2 (4.0f * amount));
        case Warp::bendPlus:
        case Warp::asymmetry:   return bend();
        case Warp::bendMinus:   return -bend();
        case Warp::pulseWidth:  return faster (1.0f / (1.0f - 0.97f * amount));
        case Warp::quantize:    return std::exp2 (9.0f - 8.0f * amount);
        case Warp::fold:        return 1.0f + 7.0f * amount;
        case Warp::mirror:
        case Warp::off:         break;
    }

    return amount;
}

WarpBandwidth warpBandwidth (Warp warp, float shape)
{
    // The spectrum of an edge blend is down by 60 dB this far out.
    constexpr double edge = 4.0 / warpEdgeSamples;

    switch (warp)
    {
        case Warp::sync:
        case Warp::pulseWidth:  return { (double) shape, shape > 1.0f ? edge : 0.0 };
        case Warp::mirror:      return shape > 0.0f ? WarpBandwidth { 2.0, edge } : WarpBandwidth {};

        // The fastest turn of the phase, and the sidebands that reach beyond it.
        case Warp::fold:        return { shape > 1.0f ? 1.0 + 0.5 * pi * shape + 2.0 * std::min (1.0, (double) shape - 1.0) : 1.0 };

        case Warp::bendPlus:
        case Warp::bendMinus:
        case Warp::asymmetry:
        {
            // The phase runs up to k times faster. Sidebands reach about as far again beyond that.
            const double k = (1.0 + std::abs (shape)) / (1.0 - std::abs (shape));
            return { 2.0 * k - 1.0 };
        }

        case Warp::quantize:
        case Warp::off:         break;
    }

    return {};
}

std::uint32_t OscillatorPass::phaseAfter (std::uint32_t samples) const
{
    return phase + samples * increment + samples * (samples - 1) / 2 * (std::uint32_t) incrementStep;
}

OscillatorKernel avx2OscillatorKernel();

OscillatorKernel baselineOscillatorKernel()     { return addOscillator; }
OscillatorKernel fastestOscillatorKernel()      { return hasAvx2() ? avx2OscillatorKernel() : addOscillator; }
}
