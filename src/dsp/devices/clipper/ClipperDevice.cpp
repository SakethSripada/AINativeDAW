#include "ClipperDevice.h"
#include "dsp/core/FastMath.h"
#include <utility>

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
    for (auto& g : gains) g.assign ((std::size_t) (2 * delay + factor * maxBlockSize), 1.0f);
    reset();
}

void ClipperDevice::Linking::reset()
{
    for (auto& g : gains) std::fill (g.begin(), g.end(), 1.0f);
    lastBlock = 0;
}

/** Works out how much each side has to go down with the other. The curve gives its sound out later,
    so for each sample the gains around it are known. */
void ClipperDevice::Linking::listen (const float* const* signals, const float* softness, const float* amounts, int numSamples)
{
    const int numHigh = numSamples * factor;
    for (auto& g : gains) std::copy_n (g.begin() + lastBlock, 2 * delay, g.begin());
    lastBlock = numHigh;

    for (int i = 0; i < numHigh; ++i)
    {
        const curves::Clip shape { softness[i / factor] };
        const float sides[] { std::abs (signals[0][i]), std::abs (signals[1][i]) };
        const float louder = std::max (sides[0], sides[1]);
        const auto place = (std::size_t) (2 * delay + i);

        if (louder <= 1.0f - std::max (shape.softness, curves::Clip::narrowest))
        {
            gains[0][place] = gains[1][place] = 1;                  // nothing is cut
            continue;
        }

        const float kept = shape.value (louder) / louder;
        for (std::size_t c = 0; c < 2; ++c)
        {
            const float own = sides[c] > 0.0f ? shape.value (sides[c]) / sides[c] : 1.0f;
            gains[c][place] = 1.0f + amounts[i / factor] * (kept / own - 1.0f);
        }
    }
}

void ClipperDevice::Linking::apply (float* const* signals, int numSamples) const
{
    // The gain has a corner wherever the louder side passes the ceiling. Rounded over a few samples on both
    // sides, it folds back far less.
    static constexpr float weights[] { 0.2f, 0.18090170f, 0.13090170f, 0.06909830f, 0.01909830f };

    for (std::size_t c = 0; c < 2; ++c)
        for (int i = 0; i < numSamples * factor; ++i)
        {
            const float* here = gains[c].data() + delay + i;
            float gain = here[0];
            if (delay == 4)
            {
                gain *= weights[0];
                for (int k = 1; k <= 4; ++k) gain += weights[k] * (here[k] + here[-k]);
            }
            signals[c][i] *= gain;
        }
}

void ClipperDevice::cut (AntialiasedCurve& shaper, Linking& linked, float* const* signals, int numSamples, const AntialiasedCurve::Control& control)
{
    if (isLinked) linked.listen (signals, control.shape, links.data(), numSamples);
    shaper.process (signals, numSamples, control);
    if (isLinked) linked.apply (signals, numSamples);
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
    if (const bool wasLinked = std::exchange (isLinked, link.isMoving() || link.targetValue() > 0.0f); isLinked && ! wasLinked)
    {
        linking.reset();
        for (auto& l : bandLinks) l.reset();
    }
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
