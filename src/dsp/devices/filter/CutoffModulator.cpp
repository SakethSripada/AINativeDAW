#include "CutoffModulator.h"
#include "dsp/core/FastMath.h"

namespace daw::dsp::filter
{
namespace
{
constexpr double knobSeconds = 0.006;
constexpr double lfoSmoothingSeconds = 0.002;           // rounds the corners of ramps and squares
constexpr double lowest = 8.0;

double octaveOf (const Values& v, float note)
{
    return std::log2 (v[Parameter::cutoff]) + v[Parameter::keyTrack] * 0.01 * (note - 60.0) / 12.0;
}

/** A fixed random value from -1 to 1 for each cycle, so every render of a song is the same. */
double randomFor (std::int64_t cycle)
{
    auto x = (std::uint64_t) cycle * 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return (double) (x >> 11) * 0x1.0p-52 - 1.0;
}
}

void CutoffModulator::prepare (double newRate)
{
    sampleRate = newRate;
    highest = 0.49 * sampleRate;

    for (auto* s : { &octave, &envelopeAmount, &lfoAmount })
        s->prepare (sampleRate, tickLength, knobSeconds);

    lfoSmoothing = onePoleCoefficient (lfoSmoothingSeconds, sampleRate);
}

void CutoffModulator::reset (const Values& v)
{
    note = 60;
    octave.snap (octaveOf (v, note));
    envelopeAmount.snap (v[Parameter::envelopeAmount] / 12.0);
    lfoAmount.snap (v[Parameter::lfoAmount] / 12.0);
    envelope = cycles = 0;
    shape = v.choice<LfoShape> (Parameter::lfoShape);
    lfoValue = lfoAt (0);
    isStale = true;
}

void CutoffModulator::beginBlock (const Transport& transport, const Values& v)
{
    if (! v.isOn (Parameter::lfoSync))
    {
        cyclesPerSample = v[Parameter::lfoRate] / sampleRate;
        return;
    }

    const double division = divisions[v.choice<std::size_t> (Parameter::lfoDivision)];
    cyclesPerSample = transport.beatsPerMinute / (60.0 * sampleRate * division);

    if (transport.isPlaying)
        cycles = transport.beatPosition / division;
}

bool CutoffModulator::beginTick (const Values& v)
{
    octave.beginTick (octaveOf (v, note));
    envelopeAmount.beginTick (v[Parameter::envelopeAmount] / 12.0);
    lfoAmount.beginTick (v[Parameter::lfoAmount] / 12.0);
    attack = onePoleCoefficient (v[Parameter::envelopeAttack] * 0.001, sampleRate);
    release = onePoleCoefficient (v[Parameter::envelopeRelease] * 0.001, sampleRate);
    shape = v.choice<LfoShape> (Parameter::lfoShape);
    isStale = true;
    return octave.isMoving() || envelopeAmount.isMoving() || lfoAmount.isMoving();
}

double CutoffModulator::lfoAt (double cycle) const
{
    const double whole = std::floor (cycle), phase = cycle - whole;

    switch (shape)
    {
        case LfoShape::sine:
        {
            // Two parabolas, corrected to within 0.1% of a sine.
            const double x = phase < 0.5 ? phase : phase - 1.0;
            const double y = 8.0 * x * (1.0 - 2.0 * std::abs (x));
            return y * (0.775 + 0.225 * std::abs (y));
        }

        case LfoShape::triangle:    return 1.0 - 4.0 * std::abs (phase - 0.5);
        case LfoShape::rampUp:      return 2.0 * phase - 1.0;
        case LfoShape::rampDown:    return 1.0 - 2.0 * phase;
        case LfoShape::square:      return phase < 0.5 ? 1.0 : -1.0;
        case LfoShape::random:      return randomFor ((std::int64_t) whole);
    }

    return 0;
}

void CutoffModulator::render (const Double2* listenTo, double* hz, int numSamples)
{
    const bool usesLfo = lfoAmount.isMoving() || lfoAmount.value() != 0;
    const bool isStill = ! usesLfo && ! octave.isMoving() && ! envelopeAmount.isMoving() && envelopeAmount.value() == 0;

    for (int i = 0; i < numSamples; ++i)
    {
        const Double2 level = abs (listenTo[i]);
        const double peak = std::max (level.first(), level.second());
        envelope += (peak - envelope) * (peak > envelope ? attack : release);

        if (isStill && ! isStale)
        {
            hz[i] = lastHz;
            continue;
        }

        double octaves = octave.next() + envelopeAmount.next() * std::min (envelope, 1.0);

        if (usesLfo)
        {
            lfoValue += (lfoAt (cycles + i * cyclesPerSample) - lfoValue) * lfoSmoothing;
            octaves += lfoAmount.next() * lfoValue;
        }

        hz[i] = lastHz = std::clamp (fastExp2 (octaves), lowest, highest);
        isStale = false;
    }

    cycles += numSamples * cyclesPerSample;
}
}
