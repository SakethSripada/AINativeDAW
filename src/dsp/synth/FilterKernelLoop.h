#pragma once

#include "dsp/core/Simd.h"
#include "dsp/synth/FilterKernel.h"
#include "dsp/filter/DiodeLadderBank.h"
#include "dsp/filter/LadderBank.h"

/** The filters' inner loops, compiled once per instruction set. The same rules apply as in
    OscillatorKernelLoop.h: include it only from the kernel's sources and keep the standard
    library out. */
namespace daw::dsp::polysynth::inline DAW_SIMD_NAMESPACE
{
using V = FilterValues;

struct Ramps
{
    Float8 value[V::count], step[V::count];

    explicit Ramps (const FilterBatch& batch)
    {
        const auto gather = [&] (auto&& get)
        {
            const float a = get (0), b = get (1), c = get (2), d = get (3);
            return Float8 ({ a, a, b, b }, { c, c, d, d });
        };

        for (int i = 0; i < V::count; ++i)
        {
            value[i] = gather ([&] (int lane) { return batch.lanes[lane]->value.v[i]; });
            step[i] = gather ([&] (int lane) { return batch.lanes[lane]->step.v[i]; });
        }
    }

    void advance (int used)
    {
        for (int i = 0; i < used; ++i)
            value[i] = value[i] + step[i];
    }
};

inline Float8 loadMemory (const FilterBatch& batch, int row)
{
    const auto lane = [&] (int i) { return batch.lanes[i]->memory[row]; };
    return { { lane (0)[0], lane (0)[1], lane (1)[0], lane (1)[1] }, { lane (2)[0], lane (2)[1], lane (3)[0], lane (3)[1] } };
}

inline void storeMemory (const FilterBatch& batch, int row, Float8 x)
{
    alignas (32) float values[8];
    x.store (values);

    for (int i = 0; i < 4; ++i)
        for (int channel = 0; channel < 2; ++channel)
            batch.lanes[i]->memory[row][channel] = values[2 * i + channel];
}

/** Runs one Float8 per sample, holding left and right of each voice side by side, through a filter. */
template <typename Filter>
void runLanes (const FilterBatch& batch, int numSamples, Filter&& filter)
{
    alignas (32) Float8 frames[4];

    for (int start = 0; start < numSamples; start += 4)
    {
        Float4 a[4], b[4];
        const auto turn = [] (Float4* x) { transpose (x[0], x[1], x[2], x[3]); };

        for (int i = 0; i < 2; ++i)
        {
            a[2 * i] = Float4::load (batch.left[i] + start);
            a[2 * i + 1] = Float4::load (batch.right[i] + start);
            b[2 * i] = Float4::load (batch.left[i + 2] + start);
            b[2 * i + 1] = Float4::load (batch.right[i + 2] + start);
        }

        turn (a);
        turn (b);

        for (int i = 0; i < 4; ++i)
            frames[i] = { a[i], b[i] };

        const int n = numSamples - start < 4 ? numSamples - start : 4;
        for (int i = 0; i < n; ++i)
            frames[i] = filter (frames[i]);

        for (int i = 0; i < 4; ++i)
        {
            a[i] = frames[i].low();
            b[i] = frames[i].high();
        }

        turn (a);
        turn (b);

        for (int i = 0; i < 2; ++i)
        {
            a[2 * i].store (batch.left[i] + start);
            a[2 * i + 1].store (batch.right[i] + start);
            b[2 * i].store (batch.left[i + 2] + start);
            b[2 * i + 1].store (batch.right[i + 2] + start);
        }
    }
}

/** A saturating gain: unity for a gain of 1, and limited to ±1 for a large one. */
inline Float8 driven (Float8 x, Float8 gain)
{
    const Float8 y = (gain - 1.0f) * x;
    return gain * x * inverseSqrt (mulAdd (y, y, 1.0f));
}

/** A trapezoidal state-variable section, as in dsp/filter/Svf.h, on eight lanes. */
struct Pair
{
    Float8 s1, s2;

    struct Outputs { Float8 band, low; };

    Outputs process (Float8 x, Float8 g, Float8 c1)
    {
        const Float8 band = c1 * mulAdd (g, x - s2, s1);
        const Float8 low = mulAdd (g, band, s2);
        s1 = band + band - s1;
        s2 = low + low - s2;
        return { band, low };
    }

    static Float8 solve (Float8 g, Float8 damping)      { return Float8 (1.0f) / mulAdd (g, g + damping, 1.0f); }
};

template <bool hasSecondPair, bool isMoving, bool isDriven>
void runStateVariable (const FilterBatch& batch, int numSamples)
{
    Ramps ramps (batch);
    auto& v = ramps.value;
    Pair first { loadMemory (batch, 0), loadMemory (batch, 1) };
    Pair second { loadMemory (batch, 2), loadMemory (batch, 3) };
    Float8 solved = Pair::solve (v[V::g], v[V::damping]);
    Float8 solved2 = Pair::solve (v[V::g], v[V::damping2]);

    runLanes (batch, numSamples, [&] (Float8 input)
    {
        if constexpr (isMoving)
        {
            solved = Pair::solve (v[V::g], v[V::damping]);
            if constexpr (hasSecondPair)
                solved2 = Pair::solve (v[V::g], v[V::damping2]);
        }

        Float8 x = input;
        if constexpr (isDriven)
            x = driven (x, v[V::drive]);

        const auto mixed = [&] (Pair::Outputs y, Float8 in, Float8 damping, Float8 band)
        {
            const Float8 high = in - mulAdd (damping, y.band, y.low);
            return mulAdd (v[V::high], high, mulAdd (band, y.band, v[V::low] * y.low));
        };

        Float8 y = mixed (first.process (x, v[V::g], solved), x, v[V::damping], v[V::band]);

        // Limits how high a strong resonance can build up. The limit is zero without resonance.
        const Float8 pushed = first.s1 * v[V::limit];
        first.s1 = first.s1 * inverseSqrt (mulAdd (pushed, pushed, 1.0f));

        if constexpr (hasSecondPair)
            y = mixed (second.process (y, v[V::g], solved2), y, v[V::damping2], v[V::band2]);

        y = mulAdd (v[V::dry], input, v[V::wet] * y);

        if constexpr (isMoving)
            ramps.advance (hasSecondPair ? V::band2 + 1 : V::limit + 1);

        return y;
    });

    storeMemory (batch, 0, first.s1);
    storeMemory (batch, 1, first.s2);
    storeMemory (batch, 2, second.s1);
    storeMemory (batch, 3, second.s2);
}

template <bool isMoving>
void runLadder (const FilterBatch& batch, int numSamples)
{
    Ramps ramps (batch);
    auto& v = ramps.value;
    LadderBank ladder { loadMemory (batch, 0), loadMemory (batch, 1), loadMemory (batch, 2), loadMemory (batch, 3) };
    LadderBank::Coefficients coefficients;
    coefficients.set (v[V::stageGain], v[V::feedback]);

    runLanes (batch, numSamples, [&] (Float8 input)
    {
        if constexpr (isMoving)
            coefficients.set (v[V::stageGain], v[V::feedback]);

        const auto taps = ladder.process (input * v[V::drive], coefficients);
        const Float8 y = mulAdd (v[V::tap0], taps.input, mulAdd (v[V::tap1], taps.y1,
                         mulAdd (v[V::tap2], taps.y2, mulAdd (v[V::tap3], taps.y3, v[V::tap4] * taps.y4))));
        const Float8 output = mulAdd (v[V::dry], input, v[V::wet] * y);

        if constexpr (isMoving)
            ramps.advance (V::tap4 + 1);

        return output;
    });

    storeMemory (batch, 0, ladder.s1);
    storeMemory (batch, 1, ladder.s2);
    storeMemory (batch, 2, ladder.s3);
    storeMemory (batch, 3, ladder.s4);
}

template <bool isMoving>
void runDiode (const FilterBatch& batch, int numSamples)
{
    Ramps ramps (batch);
    auto& v = ramps.value;
    DiodeLadderBank ladder { loadMemory (batch, 0), loadMemory (batch, 1), loadMemory (batch, 2), loadMemory (batch, 3) };
    DiodeLadderBank::Coefficients coefficients;
    coefficients.set (v[V::diodeGain], v[V::diodeFeedback]);

    runLanes (batch, numSamples, [&] (Float8 input)
    {
        if constexpr (isMoving)
            coefficients.set (v[V::diodeGain], v[V::diodeFeedback]);

        const auto taps = ladder.process (input * v[V::drive], coefficients);
        const Float8 y = mulAdd (v[V::diode1], taps.y1, mulAdd (v[V::diode2], taps.y2, mulAdd (v[V::diode3], taps.y3, v[V::diode4] * taps.y4)));
        const Float8 output = mulAdd (v[V::dry], input, v[V::wet] * y);

        if constexpr (isMoving)
            ramps.advance (V::diode4 + 1);

        return output;
    });

    storeMemory (batch, 0, ladder.s1);
    storeMemory (batch, 1, ladder.s2);
    storeMemory (batch, 2, ladder.s3);
    storeMemory (batch, 3, ladder.s4);
}

template <bool isMoving>
void runFormant (const FilterBatch& batch, int numSamples)
{
    Ramps ramps (batch);
    auto& v = ramps.value;
    Pair pairs[3];
    Float8 solved[3];

    for (int i = 0; i < 3; ++i)
    {
        pairs[i] = { loadMemory (batch, 2 * i), loadMemory (batch, 2 * i + 1) };
        solved[i] = Pair::solve (v[V::g1 + i], v[V::formantDamping]);
    }

    runLanes (batch, numSamples, [&] (Float8 input)
    {
        const Float8 x = driven (input, v[V::drive]);
        Float8 sum = 0.0f;

        for (int i = 0; i < 3; ++i)
        {
            if constexpr (isMoving)
                solved[i] = Pair::solve (v[V::g1 + i], v[V::formantDamping]);

            sum = mulAdd (v[V::gain1 + i], pairs[i].process (x, v[V::g1 + i], solved[i]).band, sum);
        }

        const Float8 output = mulAdd (v[V::dry], input, v[V::wet] * v[V::formantDamping] * sum);

        if constexpr (isMoving)
            ramps.advance (V::gain3 + 1);

        return output;
    });

    for (int i = 0; i < 3; ++i)
    {
        storeMemory (batch, 2 * i, pairs[i].s1);
        storeMemory (batch, 2 * i + 1, pairs[i].s2);
    }
}

template <bool hasSecondPair>
void chooseStateVariable (const FilterBatch& batch, int n)
{
    if (batch.isMoving)
        return batch.isDriven ? runStateVariable<hasSecondPair, true, true> (batch, n) : runStateVariable<hasSecondPair, true, false> (batch, n);

    return batch.isDriven ? runStateVariable<hasSecondPair, false, true> (batch, n) : runStateVariable<hasSecondPair, false, false> (batch, n);
}

inline void runFilter (FilterFamily family, const FilterBatch& batch, int n)
{
    switch (family)
    {
        case FilterFamily::onePair:     chooseStateVariable<false> (batch, n); break;
        case FilterFamily::twoPairs:    chooseStateVariable<true> (batch, n); break;
        case FilterFamily::ladder:      batch.isMoving ? runLadder<true> (batch, n) : runLadder<false> (batch, n); break;
        case FilterFamily::formant:     batch.isMoving ? runFormant<true> (batch, n) : runFormant<false> (batch, n); break;
        case FilterFamily::diode:       batch.isMoving ? runDiode<true> (batch, n) : runDiode<false> (batch, n); break;
        case FilterFamily::comb:        break;
    }

    if (batch.isMoving)
        for (auto* lane : batch.lanes)
            for (int i = 0; i < V::count; ++i)
                lane->value.v[i] += lane->step.v[i] * (float) n;
}
}
