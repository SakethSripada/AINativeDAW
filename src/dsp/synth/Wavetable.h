#pragma once

#include "dsp/synth/OscillatorKernel.h"
#include <algorithm>
#include <complex>
#include <memory>
#include <span>
#include <vector>

namespace daw::dsp
{
/** A set of single-cycle frames, each stored at several bandwidths.

    Level L holds harmonics up to maxHarmonics >> L. Choosing the level whose top harmonic
    lands just below the aliasing limit keeps every pitch bright and clean.

    Samples are coefficients for cubic B-spline interpolation, not the waveform itself. The
    builder divides out the spline's own response, so reading is flat, and what remains above
    the band is far lower than with a Hermite read of the same length and cost. */
class Wavetable
{
public:
    static constexpr int maxHarmonics = 1024;
    static constexpr int maxFrames = 256;
    static constexpr int numLevels = 11;

    /** Harmonic amplitudes of one frame. Element h is the coefficient of e^(i 2 pi h phase)
        in a real signal, so -0.5i is a sine of amplitude 1. Element 0 (DC) is ignored. */
    using Spectrum = std::vector<std::complex<double>>;

    /** Up to maxFrames frames. */
    static std::shared_ptr<const Wavetable> fromSpectra (std::span<const Spectrum>);

    /** Cuts audio into cycles of the given length, one per frame, resampling each. Audio longer
        than maxFrames cycles is cut off. Aligning turns every fundamental to phase zero, which
        stops frames from cancelling when the position moves. */
    static std::shared_ptr<const Wavetable> fromCycles (std::span<const float> audio, int samplesPerCycle, bool alignPhase);

    /** One long loop with a single level, such as noise. The length must be a power of two, from 32 to 2^20. */
    static std::shared_ptr<const Wavetable> fromLoop (std::span<const float> audio);

    /** The harmonics of one cycle of any length. */
    static Spectrum analyse (std::span<const float> cycle);

    int numFrames() const                       { return frames; }

    /** Loops have one level, whichever is asked for. */
    TableView level (int index) const;

    /** The brightest level that keeps all harmonics below limitHz when the table repeats at cycleHz. */
    static int levelFor (double cycleHz, double limitHz);

    /** Interpolates one frame at a phase from 0 to 1. For display and tests. */
    float read (int levelIndex, int frame, double phase) const;

private:
    struct Level
    {
        int lengthLog2 = 0, frameStride = 0;
        std::vector<float> data;
    };

    static Level makeLevel (int length, int frames);
    static void storeFrame (Level&, int frame, std::span<const float> wave);

    int frames = 0;
    std::vector<Level> levels;
};
}
