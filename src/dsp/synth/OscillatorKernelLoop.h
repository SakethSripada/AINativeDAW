#pragma once

#include "dsp/core/Simd.h"
#include "dsp/synth/OscillatorKernel.h"
#include <cstddef>

/** The oscillator's inner loop, compiled once per instruction set. Include this only from the
    kernel's own source files, and don't use standard library functions here: an inline one
    compiled for AVX2 could end up in the baseline build. */
namespace daw::dsp::inline DAW_SIMD_NAMESPACE
{
template <typename T> T smaller (T a, T b)      { return a < b ? a : b; }
template <typename T> T larger (T a, T b)       { return a > b ? a : b; }

// Wherever a warp jumps or turns, it blends between two smooth signals over this many
// samples instead, which keeps the edge's spectrum below the point where it would fold back.
constexpr float edgeSamples = (float) warpEdgeSamples;

/** Reads four phases from one frame, or from the mix of two. */
struct TableReader
{
    const TableView& view;
    int lastFrame;
    bool isMoving;
    const float* lower;
    const float* upper;
    bool needsUpper;
    float weights[8];

    TableReader (const TableView& table, const OscillatorPass& pass)
        : view (table), lastFrame (table.numFrames - 1), isMoving (pass.positionStep != 0.0f)
    {
        select (pass.position, 0);
    }

    void select (float position, float step)
    {
        const int frame = larger (0, smaller ((int) position, lastFrame - 1));
        const float weight = position - (float) frame;
        lower = view.data + (std::ptrdiff_t) frame * view.frameStride;
        upper = lastFrame > 0 ? lower + view.frameStride : lower;
        needsUpper = isMoving || weight > 0.0f;

        // Eight samples share a pair of frames. Limiting the weight holds the nearer frame
        // for the few samples that have already crossed into the next pair.
        for (int i = 0; i < 8; ++i)
            weights[i] = larger (0.0f, smaller (weight + step * (float) i, 1.0f));
    }

    Float8 interpolate (const std::int32_t* index, Float8 t) const
    {
        Columns x = loadColumns (lower, index);

        if (needsUpper)
        {
            const Columns next = loadColumns (upper, index);
            const Float8 weight = Float8::load (weights);
            x.c0 = mulAdd (next.c0 - x.c0, weight, x.c0);
            x.c1 = mulAdd (next.c1 - x.c1, weight, x.c1);
            x.c2 = mulAdd (next.c2 - x.c2, weight, x.c2);
            x.c3 = mulAdd (next.c3 - x.c3, weight, x.c3);
        }

        // The cubic B-spline basis times six, gathered by powers of t.
        const Float8 bend = x.c0 + x.c2 - x.c1 - x.c1;
        const Float8 a0 = mulAdd (x.c1, 6.0f, bend);
        const Float8 a1 = Float8 (3.0f) * (x.c2 - x.c0);
        const Float8 a2 = Float8 (3.0f) * bend;
        const Float8 a3 = mulAdd (x.c1 - x.c2, 3.0f, x.c3 - x.c0);
        return mulAdd (mulAdd (mulAdd (a3, t, a2), t, a1), t, a0);
    }

    Float8 at (Int8 phase) const
    {
        alignas (32) std::int32_t index[8];
        (phase >> (32 - view.lengthLog2)).store (index);
        const Float8 t = Float8::fromInt ((phase << view.lengthLog2) >> 8) * Float8 (0x1p-24f);
        return interpolate (index, t);
    }

    /** For a phase from 0 to 1 inclusive. */
    Float8 at (Float8 phase) const
    {
        alignas (32) std::int32_t index[8];
        const Float8 position = phase * Float8 ((float) (1 << view.lengthLog2));
        const Int8 whole = truncate (position);
        whole.store (index);
        return interpolate (index, position - Float8::fromInt (whole));
    }
};

/** Rises smoothly from 0 to 1 while x does. */
inline Float8 smoothStep (Float8 x)
{
    x = clamp (x, 0.0f, 1.0f);
    return x * x * (Float8 (3.0f) - x - x);
}

inline Float8 blended (Float8 from, Float8 to, Float8 share)    { return mulAdd (to - from, share, from); }

/** Turns the phase so that it runs fast around one point and slowly opposite it. This is the
    map z -> (z - b) / (1 - bz) on the unit circle, which has no corner anywhere, so a bent
    sine stays free of the harsh top a piecewise bend would give it. */
inline Float8 bendPhase (Float8 phase, Float8 b)
{
    const Float8 bend = atan (b * sinCycles (phase) / (Float8 (1.0f) - b * sinCycles (phase + 0.25f)));
    return mulAdd (bend, 0.318309886f, phase);
}

template <Warp warp>
Float8 readWarped (const TableReader& table, Float8 phase, Float8 shape, float cyclesPerSample)
{
    const Float8 one (1.0f);
    const float edge = smaller (0.25f, edgeSamples * cyclesPerSample);

    if constexpr (warp == Warp::sync)
    {
        // Just before the master wraps, fade into a copy of the reset cycle that is already
        // running. The two are the same sound at the wrap, so there is no edge to alias.
        const Float8 running = table.at (fraction (phase * shape));
        const Float8 next = table.at (fraction ((phase - one) * shape));
        return blended (running, next, smoothStep ((phase - Float8 (1.0f - edge)) / Float8 (edge)));
    }
    else if constexpr (warp == Warp::bendPlus || warp == Warp::bendMinus)
    {
        return table.at (fraction (bendPhase (phase, shape)));
    }
    else if constexpr (warp == Warp::asymmetry)
    {
        // The fast point sits a quarter of the way in. Subtracting where phase zero lands
        // keeps the start of the cycle in place.
        const Float8 start = Float8 (0.318309886f) * atan (shape) + Float8 (0.25f);
        return table.at (fraction (bendPhase (phase - 0.25f, shape) + start));
    }
    else if constexpr (warp == Warp::pulseWidth)
    {
        // The table plays quickly, then its first value holds until the cycle ends. The next
        // cycle fades in early, as with sync.
        const Float8 running = table.at (fraction (phase * shape));
        const Float8 next = table.at (fraction ((phase - one) * shape));
        const Float8 held = table.at (Float8 (0.0f));
        const Float8 played = blended (running, held, smoothStep ((phase - one / shape) / Float8 (edge)));
        return blended (played, next, smoothStep ((phase - Float8 (1.0f - edge)) / Float8 (edge)));
    }
    else if constexpr (warp == Warp::mirror)
    {
        // Forwards in the first half of the cycle and backwards in the second.
        const Float8 forwards = table.at (fraction (phase + phase));
        const Float8 backwards = table.at (fraction (Float8 (0.0f) - phase - phase));
        const Float8 fromTurn = Float8 (0.25f) - abs (fraction (phase + 0.25f) - 0.5f);
        const Float8 mirrored = blended (backwards, forwards, smoothStep (fromTurn / Float8 (edge) + 0.5f));
        return blended (table.at (phase), mirrored, shape);
    }
    else if constexpr (warp == Warp::quantise)
    {
        // Holds the value in the middle of each step, because a wave often passes zero where two steps
        // or four begin, and blends into the next just before it is due.
        const Float8 plain = table.at (phase);
        const auto stepped = [&] (Float8 count)
        {
            const Float8 x = phase * count;
            const Float8 from = floor (x);
            const Float8 share = smoothStep (one - (from + one - x) / min (Float8 (edge) * count, one));
            const Float8 y = blended (table.at (fraction ((from + 0.5f) / count)), table.at (fraction ((from + 1.5f) / count)), share);

            // Steps shorter than a blend can't be drawn cleanly, and would hardly be heard.
            const Float8 fit = min (one / (Float8 (edge) * count), one);
            return blended (plain, y, fit * fit);
        };

        // Only whole numbers of steps fit a cycle, so in between two of them are mixed.
        const Float8 whole = floor (shape);
        const Float8 y = blended (stepped (whole), stepped (whole + one), shape - whole);
        return blended (plain, y, min (Float8 (691.2f) / shape - 1.35f, one));
    }
    else
    {
        const Float8 plain = table.at (phase);
        const Float8 folded = sinCycles (plain * shape * Float8 (0.25f));
        return blended (plain, folded, min ((shape - one) * Float8 (1.5f), one));
    }
}

template <Warp warp, bool hasOffset>
void render (const TableView& view, const OscillatorPass& pass, const OscillatorOutput& output)
{
    TableReader table (view, pass);

    const auto incrementStep = (std::uint32_t) pass.incrementStep;
    std::uint32_t phases[8], steps[8];
    std::uint32_t nextPhase = pass.phase, nextIncrement = pass.increment;

    // Each lane moves by the sum of the eight increments that follow it.
    for (std::uint32_t lane = 0; lane < 8; ++lane)
    {
        phases[lane] = nextPhase;
        steps[lane] = 8 * pass.increment + incrementStep * (8 * lane + 28);
        nextPhase += nextIncrement;
        nextIncrement += incrementStep;
    }

    Int8 phase = Int8::load (phases), phaseStep = Int8::load (steps);
    const Int8 phaseStepStep = Int8::all (64u * incrementStep);

    const Float8 lanes ({ 0.0f, 1.0f, 2.0f, 3.0f }, { 4.0f, 5.0f, 6.0f, 7.0f });
    Float8 left = mulAdd (lanes, pass.gainLeftStep, pass.gainLeft);
    Float8 right = mulAdd (lanes, pass.gainRightStep, pass.gainRight);
    Float8 shape = mulAdd (lanes, pass.shapeStep, pass.shape);
    const Float8 leftStep (8.0f * pass.gainLeftStep), rightStep (8.0f * pass.gainRightStep), shapeStep (8.0f * pass.shapeStep);
    const float cyclesPerSample = (float) pass.increment * 0x1p-32f;

    for (int i = 0; i < output.numSamples; i += 8)
    {
        if (table.isMoving)
            table.select (pass.position + pass.positionStep * (float) i, pass.positionStep);

        Int8 turned = phase;

        if constexpr (hasOffset)
            turned = turned + (truncate (fraction (Float8::load (output.phaseOffset + i)) * Float8 (0x1p24f)) << 8);

        Float8 y;

        if constexpr (warp == Warp::off)
            y = table.at (turned);
        else
            y = readWarped<warp> (table, Float8::fromInt (turned >> 8) * Float8 (0x1p-24f), shape, cyclesPerSample);

        mulAdd (y, left, Float8::load (output.left + i)).store (output.left + i);
        mulAdd (y, right, Float8::load (output.right + i)).store (output.right + i);

        phase = phase + phaseStep;
        phaseStep = phaseStep + phaseStepStep;
        left = left + leftStep;
        right = right + rightStep;
        shape = shape + shapeStep;
    }
}

template <bool hasOffset>
void renderWarp (const TableView& view, Warp warp, const OscillatorPass& pass, const OscillatorOutput& output)
{
    switch (warp)
    {
        case Warp::off:         return render<Warp::off, hasOffset> (view, pass, output);
        case Warp::sync:        return render<Warp::sync, hasOffset> (view, pass, output);
        case Warp::bendPlus:    return render<Warp::bendPlus, hasOffset> (view, pass, output);
        case Warp::bendMinus:   return render<Warp::bendMinus, hasOffset> (view, pass, output);
        case Warp::asymmetry:   return render<Warp::asymmetry, hasOffset> (view, pass, output);
        case Warp::pulseWidth:  return render<Warp::pulseWidth, hasOffset> (view, pass, output);
        case Warp::mirror:      return render<Warp::mirror, hasOffset> (view, pass, output);
        case Warp::quantise:    return render<Warp::quantise, hasOffset> (view, pass, output);
        case Warp::fold:        return render<Warp::fold, hasOffset> (view, pass, output);
    }
}

inline void addOscillator (const TableView& view, Warp warp, const OscillatorPass& pass, const OscillatorOutput& output)
{
    if (output.phaseOffset != nullptr)
        renderWarp<true> (view, warp, pass, output);
    else
        renderWarp<false> (view, warp, pass, output);
}
}
