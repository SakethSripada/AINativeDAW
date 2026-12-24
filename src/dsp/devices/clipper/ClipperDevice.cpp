#include "ClipperDevice.h"
#include "dsp/core/FastMath.h"

namespace daw::dsp
{
namespace
{
constexpr MeterInfo meterTable[]
{
    { "removed", "Removed", Unit::decibels },
    { "inputLevel", "Input Level", Unit::decibels },
    { "outputLevel", "Output Level", Unit::decibels }
};
}

ClipperDevice::ClipperDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = Parameters::table[i].defaultValue;

    curve.setCurve (Curve::clip);

    for (auto& c : bandCurves)
        c.setCurve (Curve::clip);
}

std::span<const MeterInfo> ClipperDevice::meters() const        { return meterTable; }

float ClipperDevice::meterValue (std::size_t index) const
{
    switch (index)
    {
        case removedMeter:  return removed.value();
        case inputMeter:    return frame.inputDb();
        case outputMeter:   return frame.outputDb();
        default:            return 0;
    }
}

void ClipperDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    numBands = 1 + (int) values[Parameters::bands];
    const int factor = Parameters::factors[(std::size_t) values[Parameters::quality]];
    const int curveDelay = AntialiasedCurve::delayOf (factor) * (numBands > 1 ? 2 : 1);

    for (auto& o : oversamplers)
        o.prepare ({ factor, Oversampler::Filter::linearPhase, sampleRate, maxChunk, curveDelay });

    for (auto& c : bandCurves)
        c.prepare (factor, maxChunk);

    curve.prepare (factor, maxChunk);
    linking.prepare (factor, maxChunk);
    for (auto& l : bandLinks) l.prepare (factor, maxChunk);
    link.prepare (sampleRate, 0.02);
    crossover.prepare (sampleRate, maxChunk);
    frame.prepare (sampleRate, latencySamples());
    clean.prepare (latencySamples(), maxChunk);
    removed.prepare (sampleRate);

    for (auto* s : { &input, &ceiling, &knee, &match, &mix })
        s->prepare (sampleRate, 0.02);

    reset();
}

void ClipperDevice::reset()
{
    applyParameters();

    for (auto* s : { &input, &ceiling, &knee, &match, &mix })
        s->snap (s->targetValue());

    link.snap (link.targetValue());
    linking.reset();
    for (auto& l : bandLinks) l.reset();
    frame.reset();
    crossover.reset();
    curve.reset();
    clean.reset();
    removed.reset();

    for (auto& o : oversamplers)
        o.reset();

    for (auto& c : bandCurves)
        c.reset();
}

void ClipperDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;
    applyParameters();
}

void ClipperDevice::applyParameters()
{
    using P = Parameters;
    input.setTarget (values[P::input]);
    ceiling.setTarget (values[P::ceiling]);
    knee.setTarget (values[P::knee] * 0.01f);
    match.setTarget (values[P::levelMatch] >= 0.5f ? -values[P::input] : 0.0f);
    mix.setTarget (values[P::mix] * 0.01f);
    link.setTarget (values[P::link] * 0.01f);

    if (numBands > 1)
        crossover.setFrequencies (std::span (&values[P::lowSplit], (std::size_t) numBands - 1));

    // The dry sound has to go through the crossover too, so the frame can't do the mixing.
    frame.setParameters (100, values[P::output], values[P::bypass] >= 0.5f);
}

void ClipperDevice::process (Block& block)
{
    frame.process (block, [this] (EffectFrame::Chunk& chunk) { processChunk (chunk); });
}

void ClipperDevice::Linking::prepare (int newFactor, int maxBlockSize)
{
    factor = newFactor;
    delay = AntialiasedCurve::delayOf (factor);
    for (auto& p : past) p.assign ((std::size_t) (delay + factor * maxBlockSize), 0.0f);
    reset();
}

void ClipperDevice::Linking::reset()
{
    for (auto& p : past) std::fill (p.begin(), p.end(), 0.0f);
    lastBlock = 0;
}

void ClipperDevice::Linking::remember (const float* const* signals, int numSamples)
{
    const int numHigh = numSamples * factor;

    for (std::size_t c = 0; c < 2; ++c)
    {
        std::copy_n (past[c].begin() + lastBlock, delay, past[c].begin());
        std::copy_n (signals[c], numHigh, past[c].begin() + delay);
    }
    lastBlock = numHigh;
}

void ClipperDevice::Linking::apply (float* const* signals, const float* softness, const float* amounts, int numSamples) const
{
    for (int i = 0; i < numSamples * factor; ++i)
    {
        const curves::Clip shape { softness[i / factor] };
        const float sides[] { std::abs (past[0][(std::size_t) i]), std::abs (past[1][(std::size_t) i]) };
        const float louder = std::max (sides[0], sides[1]);
        if (louder <= 1.0f - std::max (shape.softness, curves::Clip::narrowest)) continue;          // nothing is cut

        const float kept = shape.value (louder) / louder;
        for (std::size_t c = 0; c < 2; ++c)
        {
            const float own = sides[c] > 0.0f ? shape.value (sides[c]) / sides[c] : 1.0f;
            signals[c][i] *= 1.0f + amounts[i / factor] * (kept / own - 1.0f);
        }
    }
}

void ClipperDevice::cut (AntialiasedCurve& shaper, Linking& linked, float* const* signals, int numSamples, const AntialiasedCurve::Control& control)
{
    linked.remember (signals, numSamples);
    shaper.process (signals, numSamples, control);
    if (isLinked) linked.apply (signals, control.shape, links.data(), numSamples);
}

/** Replaces the audio with the clipped sum of the clipped bands, in units of the ceiling. It is only
    brought down to the normal rate at the end, or the second cut would fold back what the first
    one left near the top. */
void ClipperDevice::clip (EffectFrame::Chunk& chunk, const Ramp& drives, const AntialiasedCurve::Control& control)
{
    Oversampler::Buffer sum {};

    for (int b = 0; b < numBands; ++b)
    {
        float* sound[] { numBands > 1 ? crossover.band (b, 0) : chunk.audio[0], numBands > 1 ? crossover.band (b, 1) : chunk.audio[1] };

        for (auto* channel : sound)
            for (int n = 0; n < chunk.numSamples; ++n)
                channel[n] *= drives[n];

        const auto high = oversamplers[(std::size_t) b].up (sound[0], sound[1], chunk.numSamples);
        float* signals[] { high.left, high.right };

        if (numBands > 1)
            cut (bandCurves[(std::size_t) b], bandLinks[(std::size_t) b], signals, chunk.numSamples, control);

        if (b == 0)
        {
            sum = high;
            continue;
        }

        for (int n = 0; n < high.numSamples; ++n)
        {
            sum.left[n] += high.left[n];
            sum.right[n] += high.right[n];
        }
    }

    float* signals[] { sum.left, sum.right };
    cut (curve, linking, signals, chunk.numSamples, control);
    oversamplers[0].down (chunk.audio[0], chunk.audio[1], chunk.numSamples);
}

void ClipperDevice::processChunk (EffectFrame::Chunk& chunk)
{
    const int numSamples = chunk.numSamples;
    Ramp drives, ceilings, softness, noBias;
    noBias.values.fill (0.0f);
    const AntialiasedCurve::Control control { noBias.data(), softness.data(), ! knee.isMoving() };
    knee.fill (softness.data(), numSamples);
    isLinked = link.isMoving() || link.targetValue() > 0.0f;
    link.fill (links.data(), numSamples);
    ceiling.fill (ceilings.data(), numSamples);

    for (int n = 0; n < numSamples; ++n)
        drives[n] = fastDbToGain (input.next() - ceilings[n]);

    if (numBands > 1)
    {
        crossover.process (chunk.audio[0], chunk.audio[1], numSamples);

        for (std::size_t c = 0; c < 2; ++c)
        {
            std::copy_n (crossover.band (0, c), numSamples, chunk.audio[c]);

            for (int b = 1; b < numBands; ++b)
                for (int n = 0; n < numSamples; ++n)
                    chunk.audio[c][n] += crossover.band (b, c)[n];
        }
    }

    clean.push (chunk.audio[0], chunk.audio[1], numSamples);
    clip (chunk, drives, control);
    const float limit = values[Parameters::strict] >= 0.5f ? 1.0f : 1.0e9f;
    float before = 0, after = 0;

    for (int n = 0; n < numSamples; ++n)
    {
        const float wet = mix.next(), gain = fastDbToGain (ceilings[n] + match.next());

        for (std::size_t c = 0; c < 2; ++c)
        {
            const float x = clean.delayed (c)[n], y = std::clamp (chunk.audio[c][n], -limit, limit);
            before = std::max (before, std::abs (x) * drives[n]);
            after = std::max (after, std::abs (y));
            chunk.audio[c][n] = x + wet * (y * gain - x);
        }
    }

    removed.update (before > after && after > 0.0f ? gainToDb (before) - gainToDb (after) : 0.0f, numSamples);
}
}
