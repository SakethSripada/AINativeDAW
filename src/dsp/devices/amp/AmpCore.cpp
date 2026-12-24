#include "AmpCore.h"
#include "dsp/core/FastMath.h"

namespace daw::dsp::amp
{
namespace
{
struct Voicing
{
    int numStages;
    double leastDb, mostDb;                             // of gain in front of all tubes together
    double uneven;                                      // of a tube
    double couplingHz, capacitanceHz;                   // what is lost between two tubes
    double powerDb;                                     // of the power stage at Master 0
    ToneParts parts;
};

constexpr ToneParts american { 250e3, 1e6, 25e3, 56e3, 250e-12, 20e-9, 20e-9 }, british { 220e3, 1e6, 25e3, 33e3, 470e-12, 22e-9, 22e-9 },
                    low { 250e3, 1e6, 25e3, 100e3, 330e-12, 47e-9, 33e-9 };

constexpr std::array<Voicing, (std::size_t) Model::numModels> voicings
{{
    { 1, 0, 20, 0.15, 15, 16000, -10, american },
    { 2, 2, 42, 0.35, 25, 13000, -4, american },
    { 3, 6, 56, 0.30, 60, 11000, -4, british },
    { 4, 20, 74, 0.25, 90, 9500, -6, british },
    { 2, 0, 36, 0.25, 12, 9000, -4, low }
}};

constexpr double stackMakeup = 3.2;                     // about what the tone controls take in the middle
constexpr double reference = 0.2, presenceHz = 2600;

const Voicing& voicingOf (const Values& v)              { return voicings[(std::size_t) v[model]]; }
double curve (double x)                                 { return x / std::sqrt (1 + x * x); }

/** The tube's gain at rest is one, however unevenly it is set. */
double slopeFor (double uneven)                         { return std::pow (1 + uneven * uneven, 1.5); }

double stageGainOf (const Values& v)
{
    const auto& a = voicingOf (v);
    return std::pow (10.0, (a.leastDb + (a.mostDb - a.leastDb) * v[gain] * 0.01) / 20 / a.numStages);
}

double powerGainOf (const Values& v)                    { return std::pow (10.0, (voicingOf (v).powerDb + 0.28 * v[master]) / 20); }

ToneStack::Analog stackFor (const Voicing& a, double bassKnob, double middleKnob, double trebleKnob)
{
    return ToneStack::analogFor (a.parts, trebleKnob, middleKnob, bassKnob);
}
}

double AmpCore::toneDb (const Values& v, double hz)
{
    const auto bump = [&] { const double r = hz / 90, q = 1.1; return 1 / (1 + q * q * (r - 1 / r) * (r - 1 / r)); };
    const double lift = v[presence] * 0.01 * 2.2, weight = v[depth] * 0.01 * 1.6, high = 1 / (1 + std::pow (presenceHz / hz, 2)), bumped = bump();
    return ToneStack::gainDb (stackFor (voicingOf (v), v[bass] * 0.01, v[middle] * 0.01, v[treble] * 0.01), hz) + 20 * std::log10 (stackMakeup)
         + 10 * std::log10 (1 + (lift * lift + 2 * lift) * high) + 10 * std::log10 (1 + (weight * weight + 2 * weight) * bumped);
}

void AmpCore::prepare (double rate)
{
    sampleRate = rate;
    factor = rate > 100000 ? 2 : rate > 50000 ? 4 : 8;
    highRate = rate * factor;
    oversampler.prepare ({ .factor = factor, .sampleRate = rate, .maxBlockSize = maxChunk });
    for (auto* s : { &stageGain, &powerGain, &makeup, &sagAmount, &brightShare }) s->prepare (rate, 0.08);
    fade.prepare (rate, 0.012);
    glide = onePoleCoefficient (0.025, rate / tick);
    gridUp = onePoleCoefficient (0.004, highRate);
    gridDown = onePoleCoefficient (0.06, highRate);
    supplyUp = onePoleCoefficient (0.012, highRate);
    supplyDown = onePoleCoefficient (0.14, highRate);
}

void AmpCore::set (const Values& v)
{
    values = v;
    wanted = { v[tight] * 0.01, v[bass] * 0.01, v[middle] * 0.01, v[treble] * 0.01, v[presence] * 0.01, v[depth] * 0.01 };
    areKnobsMoving = true;
    fade.setTarget ((Model) (int) v[model] == active ? 1.0f : 0.0f);

    // A tone goes through all the curves once, to know how loud it will be.
    const auto& a = voicings[(std::size_t) active];
    const double each = stageGainOf (v), push = powerGainOf (v), offset = a.uneven, slope = slopeFor (offset);
    double level = reference;
    for (int i = 0; i < a.numStages; ++i) level = 0.5 * (curve (level * each + offset) - curve (offset - level * each)) * slope;
    level = curve (level * push);

    stageGain.setTarget (gainToDb ((float) each));
    powerGain.setTarget (gainToDb ((float) push));
    makeup.setTarget (gainToDb ((float) (reference / std::max (level, 1.0e-4))));
    sagAmount.setTarget (v[sag] * 0.012f);
    brightShare.setTarget (v[bright] >= 0.5f ? (float) (1.6 * (1 - 0.7 * v[gain] * 0.01)) : 0.0f);
}

void AmpCore::adoptModel()
{
    active = (Model) (int) values[model];
    set (values);
    for (auto* s : { &stageGain, &powerGain, &makeup }) s->snap (s->targetValue());
    fade.setTarget (1);
    clear();
    updateFilters();
}

void AmpCore::clear()
{
    const double offset = voicings[(std::size_t) active].uneven;
    for (auto& s : stages)
    {
        s = {};
        (void) s.curve.process (offset);                // as if silence had gone through it for ever
    }
    stack.reset();
    for (auto* p : { &tightCut, &brightCut, &presenceSplit, &depthLow, &depthHigh }) *p = {};
    power.reset();
    supply = {};
}

void AmpCore::reset (const Values& v)
{
    set (v);
    knobs = wanted;
    areKnobsMoving = false;
    adoptModel();
    for (auto* s : { &stageGain, &powerGain, &makeup, &sagAmount, &brightShare, &fade }) s->snap (s->targetValue());
    oversampler.reset();
    untilTick = 0;
}

void AmpCore::updateFilters()
{
    const auto& a = voicings[(std::size_t) active];
    const auto pole = [&] (double hz) { const double g = fastTanPi (std::min (0.45, hz / highRate)); return g / (1 + g); };
    tightC = pole (20 * std::pow (20.0, knobs[0]));
    stack.set (stackFor (a, knobs[1], knobs[2], knobs[3]), highRate);
    brightC = pole (1800);
    couplingC = pole (a.couplingHz);
    capacitanceC = pole (a.capacitanceHz);
    presenceC = pole (presenceHz);
    presenceGain = knobs[4] * 2.2;
    depthGain = knobs[5] * 1.6;
    depthLowC = pole (150);
    depthHighC = pole (54);
}

void AmpCore::process (float* left, float* right, int numSamples)
{
    for (int start = 0; start < numSamples;)
    {
        if (untilTick == 0)
        {
            untilTick = tick;

            if (areKnobsMoving)
            {
                double farthest = 0;
                for (std::size_t i = 0; i < knobs.size(); ++i)
                {
                    knobs[i] += (wanted[i] - knobs[i]) * glide;
                    farthest = std::max (farthest, std::abs (wanted[i] - knobs[i]));
                }
                if (farthest < 1.0e-5) { knobs = wanted; areKnobsMoving = false; }
                updateFilters();
            }

            if (active != (Model) (int) values[model] && ! fade.isMoving() && fade.targetValue() == 0) adoptModel();
        }

        const int count = std::min (untilTick, numSamples - start);
        processTick (left + start, right + start, count);
        start += count;
        untilTick -= count;
    }
}

void AmpCore::processTick (float* left, float* right, int numSamples)
{
    const auto& a = voicings[(std::size_t) active];
    const auto high = oversampler.up (left, right, numSamples);
    const double offset = a.uneven, rest = curve (offset), slope = slopeFor (offset);
    const float upright = a.numStages % 2 == 0 ? 1.0f : -1.0f;       // each tube turns the wave over
    std::array<float, tick> levels;

    for (int n = 0; n < numSamples; ++n)
    {
        const double each = fastDbToGain (stageGain.next()), push = fastDbToGain (powerGain.next()), give = sagAmount.next(), shine = brightShare.next();
        levels[(std::size_t) n] = upright * fastDbToGain (makeup.next()) * fade.next();

        for (int i = n * factor; i < (n + 1) * factor; ++i)
        {
            Double2 x = tightCut.high ({ high.left[i], high.right[i] }, tightC);
            x += brightCut.high (x, brightC) * shine;

            for (int s = 0; s < a.numStages; ++s)
            {
                auto& stage = stages[(std::size_t) s];

                // Each tube turns the wave over. A loud wave charges the capacitor in front of the next one, which moves its resting point.
                const Double2 driven = x * -each, loud = min (max (driven - 1.0, 0.0), 3.0);
                const Double2 rising = max (loud - stage.grid, 0.0);
                stage.grid = stage.grid + rising * gridUp - max (stage.grid - loud, 0.0) * gridDown;
                const Double2 y = (stage.curve.process (driven - stage.grid * 0.12 + offset) - rest) * slope;
                x = stage.capacitance.low (stage.coupling.high (y, couplingC), capacitanceC);
            }

            x = stack.process (x) * stackMakeup;

            const Double2 needed = abs (x) * push, more = max (needed - supply, 0.0);
            supply = supply + more * supplyUp - max (supply - needed, 0.0) * supplyDown;
            const Double2 full = Double2 (1.0) / (supply * give + 1.0);
            x = power.process (x * push * full) * (full * 0.4 + 0.6);

            x += presenceSplit.high (x, presenceC) * presenceGain;
            x += depthHigh.high (depthLow.low (x, depthLowC), depthHighC) * (depthGain * 1.36);
            high.left[i] = (float) x.first();
            high.right[i] = (float) x.second();
        }
    }

    oversampler.down (left, right, numSamples);

    for (int n = 0; n < numSamples; ++n)
    {
        left[n] *= levels[(std::size_t) n];
        right[n] *= levels[(std::size_t) n];
    }
}
}
