#pragma once

#include "dsp/devices/fm/FmKernel.h"
#include "dsp/synth/OscillatorKernelLoop.h"
#include <new>

/** Compiled once per instruction set. Include this only from the kernel's own source files, and don't
    use standard library functions here: an inline one compiled for AVX2 could end up in the baseline
    build. */
namespace daw::dsp::fm::inline DAW_SIMD_NAMESPACE
{
inline Float8 load8 (const float* p)    { return Float8::load (p); }

/** The waveform at eight phases. */
struct WaveReader
{
    bool isSine;
    TableReader table;

    static OscillatorPass still (int frame)
    {
        OscillatorPass pass;
        pass.position = (float) (frame < 0 ? 0 : frame);
        return pass;
    }

    explicit WaveReader (const WaveView& w) : isSine (w.frame < 0), table (w.table, still (w.frame)) {}

    Float8 at (Int8 phase, Float8 offset) const
    {
        if (isSine) return sinCycles (mulAdd (Float8::fromInt (phase >> 8), Float8 (0x1p-24f), offset));
        return table.at (phase + (truncate (fraction (offset) * Float8 (0x1p24f)) << 8));
    }
};

inline void renderPass (const OperatorPass& pass)
{
    const auto step = (std::uint32_t) pass.incrementStep;
    std::uint32_t phases[8], steps[8];
    std::uint32_t nextPhase = pass.phase, nextIncrement = pass.increment;

    // Each lane moves by the sum of the eight increments that follow it.
    for (std::uint32_t lane = 0; lane < 8; ++lane)
    {
        phases[lane] = nextPhase;
        steps[lane] = 8 * pass.increment + step * (8 * lane + 28);
        nextPhase += nextIncrement;
        nextIncrement += step;
    }

    Int8 phase = Int8::load (phases), phaseStep = Int8::load (steps);
    const Int8 phaseStepStep = Int8::all (64u * step);
    const auto& wave = *pass.wave;
    const bool isFading = wave.share < 1.0f;
    const WaveReader now (wave.now), before (isFading ? wave.before : wave.now);
    const Float8 lanes ({ 0.0f, 1.0f, 2.0f, 3.0f }, { 4.0f, 5.0f, 6.0f, 7.0f });

    for (int i = 0; i < pass.numSamples; i += 8)
    {
        const Float8 offset = pass.offset != nullptr ? load8 (pass.offset + i) : Float8 (0.0f);
        Float8 y = now.at (phase, offset);

        if (isFading)
        {
            const Float8 share = min (Float8 (1.0f), mulAdd (lanes + Float8 ((float) (pass.first + i)), Float8 (wave.step), Float8 (wave.share)));
            y = blended (before.at (phase, offset), y, share);
        }

        y.store (pass.output + i);
        phase = phase + phaseStep;
        phaseStep = phaseStep + phaseStepStep;
    }
}

template <int numLanes>
void renderLoopLanes (OperatorLoop& loop)
{
    struct State
    {
        Int8 phase, increment, step;
        Float8 last, beforeLast, late, output;       // late is what goes back in a circle, half way between the last two
        WaveReader now, before;
        bool isFading;
    };

    alignas (State) unsigned char memory[numOperators * sizeof (State)];
    auto* states = reinterpret_cast<State*> (memory);

    for (int i = 0; i < loop.numActive; ++i)
    {
        auto& o = loop.operators[i];
        const bool isFading = o.wave->share < 1.0f;
        new (states + i) State { Int8::load (o.phase), Int8::load (o.increment), Int8::load (reinterpret_cast<const std::uint32_t*> (o.incrementStep)),
                                 load8 (o.last), load8 (o.beforeLast), Float8 (0.0f), Float8 (0.0f),
                                 WaveReader (o.wave->now), WaveReader (isFading ? o.wave->before : o.wave->now), isFading };
    }

    // The amounts lie side by side, so that eight move at a time.
    constexpr int maxLinks = OperatorLoop::maxLinks;
    alignas (32) float amounts[maxLinks] {}, amountSteps[maxLinks] {}, amountsNow[maxLinks];
    const Float8* signals[maxLinks];

    for (int i = 0; i < loop.numLinks; ++i)
    {
        const auto& l = loop.links[i];
        amounts[i] = l.index;
        amountSteps[i] = l.step;
        signals[i] = l.isLate ? &states[l.from].late : &states[l.from].output;
    }

    for (int n = 0; n < loop.numSamples; ++n)
    {
        const auto at = (float) (loop.first + n);
        int link = 0;

        for (int i = 0; i < loop.numLinks; i += 8) mulAdd (load8 (amountSteps + i), Float8 (at), load8 (amounts + i)).store (amountsNow + i);
        for (int i = 0; i < loop.numActive; ++i) states[i].late = (states[i].last + states[i].beforeLast) * Float8 (0.5f);

        for (int i = 0; i < loop.numActive; ++i)
        {
            auto& o = loop.operators[i];
            auto& s = states[i];
            Float8 offset (0.0f);

            if (o.offset != nullptr)
            {
                alignas (32) float outside[8] {};
                for (int c = 0; c < numLanes; ++c) outside[c] = o.offset[c][n];
                offset = load8 (outside);
            }

            for (; link < loop.numLinks && loop.links[link].to == i; ++link)
                offset = mulAdd (*signals[link], Float8 (amountsNow[link]), offset);

            Float8 y = s.now.at (s.phase, offset);

            if (s.isFading)
                y = blended (s.before.at (s.phase, offset), y, Float8 (smaller (1.0f, o.wave->share + o.wave->step * at)));

            s.output = y * Float8 (o.amplitude[n]);
            alignas (32) float out[8];
            s.output.store (out);
            for (int c = 0; c < numLanes; ++c) o.output[c][n] = out[c];
            s.phase = s.phase + s.increment;
            s.increment = s.increment + s.step;
        }

        for (int i = 0; i < loop.numActive; ++i)
        {
            states[i].beforeLast = states[i].last;
            states[i].last = states[i].output;
        }
    }
}

inline void renderLoop (OperatorLoop& loop)
{
    if (loop.numCopies == 1) renderLoopLanes<1> (loop);
    else                     renderLoopLanes<maxCopies> (loop);
}

inline void addRamped (float* sum, const float* source, float gain, float step, int first, int numSamples)
{
    const Float8 lanes ({ 0.0f, 1.0f, 2.0f, 3.0f }, { 4.0f, 5.0f, 6.0f, 7.0f });
    for (int i = 0; i < numSamples; i += 8)
    {
        const Float8 g = mulAdd (lanes + Float8 ((float) (first + i)), Float8 (step), Float8 (gain));
        mulAdd (load8 (source + i), g, load8 (sum + i)).store (sum + i);
    }
}
}
