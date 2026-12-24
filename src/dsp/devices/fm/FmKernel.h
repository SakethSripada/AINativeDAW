#pragma once

#include "dsp/devices/fm/FmParameters.h"
#include "dsp/synth/OscillatorKernel.h"
#include "dsp/synth/SynthVoice.h"

/** The inner loops of the FM synth, in a version for any machine and one for AVX2. */
namespace daw::dsp::fm
{
/** One value for each sample of a piece, at the voices' rate. */
using Signal = float[pieceRoom];

/** A waveform at one bandwidth. Without a frame it is a pure sine, which needs no table. */
struct WaveView
{
    TableView table;
    int frame = -1;

    bool isSine() const                 { return frame < 0; }
};

/** What an operator plays, while it may fade from one waveform to another. */
struct WaveFade
{
    WaveView now, before;
    float share = 1, step = 0;          // of the new one, and how it moves with each sample of the ramp

    bool isFading() const               { return share < 1.0f; }
};

/** Pieces are parts of a ramp. Whatever moves is worked out from where the ramp began, so that it is the
    same wherever the pieces end: in a circle of operators, the smallest difference would grow.

    One operator whose modulation is known in advance, so that several samples are worked out at once. */
struct OperatorPass
{
    std::uint32_t phase = 0, increment = 0;     // in units of 2^-32 cycles
    std::int32_t incrementStep = 0;
    const WaveFade* wave = nullptr;
    const float* offset = nullptr;              // in cycles; null for none
    float* output = nullptr;
    int first = 0, numSamples = 0;              // counted from the start of the ramp, and in this piece
};

/** Operators that modulate themselves or each other in a circle. They go sample by sample, but all
    copies of a unison side by side. */
struct OperatorLoop
{
    struct Operator
    {
        alignas (32) std::uint32_t phase[maxCopies];
        alignas (32) std::uint32_t increment[maxCopies];
        alignas (32) std::int32_t incrementStep[maxCopies];
        const WaveFade* wave;
        const float* amplitude;
        const Signal* offset;                   // for each copy, from operators outside; null for none
        Signal* output;                         // for each copy
        alignas (32) float last[maxCopies];     // the output one sample ago, and two
        alignas (32) float beforeLast[maxCopies];
    };

    /** A connection within the loop. Those that aren't from an operator before it in the order take the
        mean of the last two samples, which keeps strong feedback from flipping at every sample. */
    struct Link
    {
        int to, from;
        bool isLate;
        float index, step;                      // in cycles
    };

    Operator operators[numOperators];
    static constexpr int maxLinks = numOperators * numOperators;
    Link links[maxLinks];                       // sorted by where they lead
    int numActive = 0, numLinks = 0, numCopies = 1, first = 0, numSamples = 0;
};

struct Kernels
{
    void (*pass) (const OperatorPass&);
    void (*loop) (OperatorLoop&);

    /** Adds `source` times a ramp to `sum`. */
    void (*mixIn) (float* sum, const float* source, float gain, float step, int first, int numSamples);
};

Kernels baselineKernels();
Kernels fastestKernels();
}
