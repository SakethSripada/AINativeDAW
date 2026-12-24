#pragma once

#include <cstdint>

namespace daw::dsp
{
/** Ways of bending the phase before it reads the table. */
enum class Warp { off, sync, bendPlus, bendMinus, asymmetry, pulseWidth, mirror, quantize, fold };

/** Warps that cut the cycle up blend over this many samples at each cut. */
constexpr int warpEdgeSamples = 16;

/** The setting a warp ramps through, from an amount of 0 to 1. At 0 every warp leaves the
    sound alone. All but mirror, quantize and fold are held back when only a few harmonics fit
    below the aliasing limit. */
float warpShape (Warp, float amount, double harmonicsBelowLimit = 1024);

/** What a warp does to the bandwidth of the table it reads: the highest harmonic is first
    multiplied, then pushed up by a fixed amount in cycles per sample. */
struct WarpBandwidth
{
    double factor = 1, margin = 0;
};

WarpBandwidth warpBandwidth (Warp, float shape);

/** One bandwidth of a table. Frames are frameStride apart, and element i of a frame is the
    spline coefficient of sample i - 1. */
struct TableView
{
    const float* data = nullptr;
    int frameStride = 0, numFrames = 1, lengthLog2 = 0;
};

/** One pass over a table: a phase, and the values that ramp from the first sample to the last. */
struct OscillatorPass
{
    std::uint32_t phase = 0, increment = 0;             // in units of 2^-32 cycles
    std::int32_t incrementStep = 0;
    float gainLeft = 0, gainLeftStep = 0;
    float gainRight = 0, gainRightStep = 0;
    float position = 0, positionStep = 0;               // in frames
    float shape = 0, shapeStep = 0;                     // from warpShape()

    /** The phase after a number of samples. */
    std::uint32_t phaseAfter (std::uint32_t samples) const;
};

struct OscillatorOutput
{
    float* left = nullptr;
    float* right = nullptr;
    int numSamples = 0;
    const float* phaseOffset = nullptr;                 // in cycles, one per sample; null for none
};

/** Adds one pass to the output. Buffers are read and written in groups of eight, so they
    need room for the sample count rounded up; what lands past the count is meaningless. */
using OscillatorKernel = void (*) (const TableView&, Warp, const OscillatorPass&, const OscillatorOutput&);

/** The version for any machine, and the fastest one for this machine. */
OscillatorKernel baselineOscillatorKernel();
OscillatorKernel fastestOscillatorKernel();
}
