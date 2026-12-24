#include "dsp/synth/LaneFilter.h"
#include "dsp/core/CpuFeatures.h"
#include "dsp/filter/DiodeLadderBank.h"
#include "dsp/synth/FilterKernelLoop.h"

namespace daw::dsp::polysynth
{
FilterKernel avx2FilterKernel();

FilterKernel baselineFilterKernel()     { return runFilter; }
FilterKernel fastestFilterKernel()      { return hasAvx2() ? avx2FilterKernel() : runFilter; }

FilterFamily familyOf (FilterType type)
{
    switch (type)
    {
        case FilterType::lowPass24:
        case FilterType::bandPass24:
        case FilterType::analogLow24:
        case FilterType::highPass24:    return FilterFamily::twoPairs;
        case FilterType::ladder24:
        case FilterType::ladder12:
        case FilterType::ladderBand:
        case FilterType::ladderHigh:    return FilterFamily::ladder;
        case FilterType::combPlus:
        case FilterType::combMinus:     return FilterFamily::comb;
        case FilterType::formant:       return FilterFamily::formant;
        case FilterType::diodeLow:
        case FilterType::diodeBand:     return FilterFamily::diode;
        default:                        return FilterFamily::onePair;
    }
}

namespace
{
constexpr double highestQ = 40;
constexpr double flatQ = 0.70710678;

// A 24 dB Butterworth response is two sections of these Qs. Resonance goes to the first.
constexpr double sharpQ = 1.30656296, gentleQ = 0.54119610;

double prewarp (double hz, double rate)     { return std::tan (pi * std::clamp (hz, 5.0, rate * 0.45) / rate); }

void designStateVariable (FilterType type, const FilterSettings& s, double rate, FilterValues& out)
{
    const bool isTwoPairs = familyOf (type) == FilterFamily::twoPairs;
    const double restQ = isTwoPairs && type != FilterType::bandPass24 ? sharpQ : flatQ;
    const double k = 1.0 / (restQ * std::pow (highestQ / restQ, (double) s.resonance));
    double high = 0, band = 0, low = 0;

    switch (type)
    {
        case FilterType::bandPass12:
        case FilterType::bandPass24:    band = k; break;
        case FilterType::highPass12:
        case FilterType::highPass24:    high = 1; break;
        case FilterType::notch:         high = low = 1; break;
        case FilterType::peak:          high = low = 1; band = 1.0 / flatQ; break;

        case FilterType::morph:
            low = std::max (0.0, 1.0 - 2.0 * (double) s.morph);
            high = std::max (0.0, 2.0 * (double) s.morph - 1.0);
            band = (1.0 - low - high) * k;
            break;

        default:                        low = 1; break;
    }

    out.v[V::g] = (float) prewarp (s.cutoffHz, rate);
    out.v[V::damping] = (float) k;
    out.v[V::high] = (float) high;
    out.v[V::band] = (float) band;
    out.v[V::low] = (float) low;
    out.v[V::limit] = 0.35f * s.resonance * s.resonance * s.resonance;
    out.v[V::damping2] = (float) (type == FilterType::bandPass24 ? 1.0 / flatQ : 1.0 / gentleQ);
    out.v[V::band2] = type == FilterType::bandPass24 ? out.v[V::damping2] : 0.0f;
}

/** The same sections with a loop that loses less and less to resistance, and in the end gains: then the
    filter whistles. What bounds the whistle is a saturation of the first integrator, which also
    squashes the resonance under loud notes. Its strength follows the cutoff, because it acts once for
    every sample and a cycle of a high note has fewer of them. */
void designAnalog (FilterType type, const FilterSettings& s, double rate, FilterValues& out)
{
    const bool isSteep = type == FilterType::analogLow24;
    const double g = prewarp (s.cutoffHz, rate), rest = 1.0 / (isSteep ? sharpQ : flatQ);
    const double k = rest * std::pow (1.0 - (double) s.resonance, 1.5) - 0.06 * std::pow ((double) s.resonance, 8.0);
    out.v[V::g] = (float) g;
    out.v[V::damping] = (float) k;
    out.v[V::high] = type == FilterType::analogHigh ? 1.0f : 0.0f;
    out.v[V::band] = type == FilterType::analogBand ? (float) (0.25 + 0.75 * std::max (0.0, k)) : 0.0f;
    out.v[V::low] = type == FilterType::analogLow12 || isSteep ? 1.0f : 0.0f;
    out.v[V::limit] = (float) (0.55 * std::sqrt (g / (1.0 + g)));
    out.v[V::damping2] = (float) (1.0 / gentleQ);
}

void designDiode (FilterType type, const FilterSettings& s, double rate, FilterValues& out)
{
    out.v[V::diodeGain] = (float) prewarp (s.cutoffHz, rate) / DiodeLadderBank::whistleRatio;
    out.v[V::diodeFeedback] = 1.2f * DiodeLadderBank::whistleFeedback * s.resonance;
    out.v[V::diode4] = type == FilterType::diodeLow ? 1.0f : -1.0f;
    out.v[V::diode2] = type == FilterType::diodeLow ? 0.0f : 1.0f;

    // Feedback takes away level below the cutoff, more than in the other ladder. This gives most of it back.
    out.v[V::wet] *= (1.0f + 0.35f * out.v[V::diodeFeedback]) * dbToGain (-0.7f * s.driveDb);
}

void designLadder (FilterType type, const FilterSettings& s, double rate, FilterValues& out)
{
    const double g = prewarp (s.cutoffHz, rate);
    out.v[V::stageGain] = (float) (g / (1.0 + g));
    out.v[V::feedback] = 4.2f * s.resonance;

    // Each stage is L = 1 / (1 + s) and 1 - L is its high-pass, so products of the two expand
    // into these weights on the taps.
    static constexpr float weights[][5] { { 0, 0, 0, 0, 1 }, { 0, 0, 1, 0, 0 }, { 0, 0, 4, -8, 4 }, { 1, -4, 6, -4, 1 } };
    const auto& chosen = weights[(int) type - (int) FilterType::ladder24];
    std::copy_n (chosen, 5, out.v + V::tap0);

    // Feedback takes away level below the cutoff. This gives part of it back.
    if (type == FilterType::ladder24 || type == FilterType::ladder12)
        out.v[V::wet] *= 1.0f + 0.3f * out.v[V::feedback];

    // Turn the loudness back down as the drive goes up, though not all the way.
    out.v[V::wet] *= dbToGain (-0.7f * s.driveDb);
}

void designFormant (const FilterSettings& s, double rate, FilterValues& out)
{
    static constexpr double vowels[5][3] { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } };
    static constexpr float gains[] { 1.0f, 0.6f, 0.35f };
    const double x = (double) s.morph * 4.0;
    const auto from = std::min (3, (int) x);

    // The cutoff shifts all three resonances together; at 1 kHz they are those of a voice.
    for (int i = 0; i < 3; ++i)
    {
        const double hz = vowels[from][i] * std::pow (vowels[from + 1][i] / vowels[from][i], x - from);
        out.v[V::g1 + i] = (float) prewarp (hz * (double) s.cutoffHz / 1000.0, rate);
        out.v[V::gain1 + i] = gains[i] * 1.5f;
    }

    out.v[V::formantDamping] = (float) (1.0 / (4.0 * std::pow (8.0, (double) s.resonance)));
}

void designComb (FilterType type, const FilterSettings& s, double rate, FilterValues& out)
{
    const double feedback = 0.995 * std::sqrt ((double) s.resonance);
    const double dampingHz = 20000.0 * std::pow (0.02, (double) s.morph);
    const auto c = Comb::Coefficients::design (s.cutoffHz, type == FilterType::combPlus ? feedback : -feedback, dampingHz, rate, 1 << 20);
    out.v[V::delay] = c.delay;
    out.v[V::combFeedback] = c.feedback;
    out.v[V::combDamping] = c.damping;
    out.v[V::wet] *= (float) std::sqrt (1.0 - feedback * feedback * 0.98);
}
}

FilterValues designFilter (FilterType type, const FilterSettings& s, double rate)
{
    FilterValues out {};
    out.v[V::dry] = 1.0f - s.mix;
    out.v[V::wet] = s.mix;
    out.v[V::drive] = dbToGain (s.driveDb);

    switch (familyOf (type))
    {
        case FilterFamily::onePair:
        case FilterFamily::twoPairs:
            type >= FilterType::analogLow12 ? designAnalog (type, s, rate, out) : designStateVariable (type, s, rate, out);
            break;

        case FilterFamily::diode:       designDiode (type, s, rate, out); break;
        case FilterFamily::ladder:      designLadder (type, s, rate, out); break;
        case FilterFamily::formant:     designFormant (s, rate, out); break;
        case FilterFamily::comb:        designComb (type, s, rate, out); break;
    }

    return out;
}

void LaneFilter::start (FilterType newType, std::span<float> leftMemory, std::span<float> rightMemory)
{
    type = newType;
    hasStarted = false;
    state = {};

    if (family() == FilterFamily::comb)
    {
        combs[0].start (leftMemory);
        combs[1].start (rightMemory);
        longestDelay = (float) leftMemory.size() - 4.0f;
    }
}

void LaneFilter::setTarget (const FilterSettings& wanted, double rate, int samples, bool hasArrived)
{
    const bool isNew = ! hasStarted || wanted != settings;

    if (isNew)
    {
        settings = wanted;
        target = designFilter (type, wanted, rate);

        if (family() == FilterFamily::comb)
            target.v[V::delay] = std::min (target.v[V::delay], longestDelay);
    }

    if (! hasStarted || (hasArrived && ! isNew))
    {
        state.value = target;
        state.step = {};
        state.isMoving = false;
        hasStarted = true;
        return;
    }

    if (! isNew && ! state.isMoving)
        return;

    state.isMoving = true;

    for (int i = 0; i < V::count; ++i)
        state.step.v[i] = (target.v[i] - state.value.v[i]) / (float) samples;
}

void LaneFilter::processComb (float* left, float* right, int numSamples)
{
    auto& v = state.value.v;
    const auto& step = state.step.v;

    for (int i = 0; i < numSamples; ++i)
    {
        const Comb::Coefficients c { v[V::delay], v[V::combFeedback], v[V::combDamping] };
        left[i] = v[V::dry] * left[i] + v[V::wet] * combs[0].process (left[i] * v[V::drive], c);
        right[i] = v[V::dry] * right[i] + v[V::wet] * combs[1].process (right[i] * v[V::drive], c);

        if (state.isMoving)
            for (int n = 0; n < V::count; ++n)
                v[n] += step[n];
    }
}
}
