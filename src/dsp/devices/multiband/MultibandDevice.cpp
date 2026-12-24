#include "MultibandDevice.h"
#include "dsp/core/FastMath.h"
#include "dsp/dynamics/GainComputer.h"

namespace daw::dsp
{
using namespace multiband;

namespace
{
float slopeOf (float ratio)     { return ratio >= infiniteRatio ? 1.0f : reductionSlope (ratio); }
}

MultibandDevice::MultibandDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = parameterTable()[i].defaultValue;
}

float MultibandDevice::meterValue (std::size_t index) const
{
    if (index == inputMeter)    return frame.inputDb();
    if (index == outputMeter)   return frame.outputDb();

    const auto& band = bands[std::min ((index - 2) / 2, bands.size() - 1)];
    return index % 2 == 0 ? gainToDb (band.level.value()) : band.gainChange.load (std::memory_order_relaxed);
}

void MultibandDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    numBands = 1 + (int) value (Global::bands);
    frame.prepare (sampleRate, 0);
    crossover.prepare (sampleRate, maxChunk);
    keyCrossover.prepare (sampleRate, maxChunk);
    input.prepare (sampleRate, 0.02);
    mix.prepare (sampleRate, 0.02);

    for (auto& band : bands)
    {
        band.dynamics.prepare (sampleRate, 0);
        band.gain.prepare (sampleRate, 0.02);
        band.audible.prepare (sampleRate, 0.01);
        band.level.prepare (sampleRate);
    }

    reset();
}

void MultibandDevice::reset()
{
    applyGlobals();
    input.snap (input.targetValue());
    mix.snap (mix.targetValue());
    frame.reset();
    crossover.reset();
    keyCrossover.reset();
    wasKeyed = false;

    for (auto& band : bands)
    {
        band.dynamics.reset();
        band.gain.snap (band.gain.targetValue());
        band.audible.snap (band.audible.targetValue());
        band.level.reset();
        band.gainChange.store (0, std::memory_order_relaxed);
    }
}

void MultibandDevice::setParameter (std::size_t index, float newValue)
{
    values[index] = newValue;

    if (index < (std::size_t) numGlobals)
    {
        applyGlobals();
        return;
    }

    const auto place = (int) index - numGlobals;
    const auto parameter = (PerBand) (place % numPerBand);

    if (parameter == PerBand::solo || parameter == PerBand::mute)
        applyAudible();
    else
        applyBand (place / numPerBand);
}

void MultibandDevice::applyGlobals()
{
    input.setTarget (dbToGain (value (Global::input)));
    mix.setTarget (value (Global::mix) * 0.01f);

    if (numBands > 1)
    {
        const auto splits = splitsFrom (values, numBands);

        for (auto* c : { &crossover, &keyCrossover })
            c->setFrequencies (std::span (splits).first ((std::size_t) numBands - 1));
    }

    for (int band = 0; band < maxBands; ++band)
        applyBand (band);

    applyAudible();

    // The splits turn the phase, so the original is blended in from the bands and not by the frame.
    frame.setParameters (100, value (Global::output), value (Global::bypass) >= 0.5f);
}

void MultibandDevice::applyBand (int band)
{
    using C = DynamicsCore::Curve;
    const auto of = [&] (PerBand p) { return value (band, p); };
    const float amount = value (Global::amount) * 0.01f;
    const float down = amount * value (Global::downward) * 0.01f, up = amount * value (Global::upward) * 0.01f;
    const float knee = of (PerBand::knee), range = of (PerBand::range), lowRatio = of (PerBand::lowRatio);
    const float lowRange = lowRatio > 1.0f ? range : 0.0f;                         // switches that half off
    const double time = value (Global::time) * 0.01;

    // Scaling the slope and the range together scales the change in level, in decibels.
    DynamicsCore::Settings settings;
    settings.above = { of (PerBand::threshold), down * slopeOf (of (PerBand::ratio)), knee, down * range };

    if ((LowMode) (int) of (PerBand::lowMode) == LowMode::lift)
        settings.below = { of (PerBand::lowThreshold), -up * slopeOf (lowRatio), knee, std::min (DynamicsCore::mostBoostDb, up * lowRange) };
    else
        settings.below = { of (PerBand::lowThreshold), down * C::downwardExpansion (lowRatio), knee, down * lowRange };

    settings.timing.attackSeconds = of (PerBand::attack) * 0.001 * time;
    settings.timing.releaseSeconds = of (PerBand::release) * 0.001 * time;
    settings.stereoLink = value (Global::stereoLink) * 0.01f;

    // Waiting for half a wave of the lowest note in the band keeps the gain from riding on single waves.
    const float lowestHz = band == 0 ? 50.0f : std::max (50.0f, splitsFrom (values, numBands)[(std::size_t) std::min (band, maxBands - 1) - 1]);
    settings.holdSeconds = 0.5 / lowestHz;

    bands[(std::size_t) band].dynamics.setSettings (settings);
    bands[(std::size_t) band].gain.setTarget (dbToGain (of (PerBand::gain)));
}

void MultibandDevice::applyAudible()
{
    const auto isOn = [this] (int band, PerBand p) { return value (band, p) >= 0.5f; };
    bool hasSolo = false;

    for (int band = 0; band < numBands; ++band)
        hasSolo = hasSolo || isOn (band, PerBand::solo);

    for (int band = 0; band < maxBands; ++band)
        bands[(std::size_t) band].audible.setTarget (! isOn (band, PerBand::mute) && (! hasSolo || isOn (band, PerBand::solo)) ? 1.0f : 0.0f);
}

void MultibandDevice::process (Block& block)
{
    frame.process (block, [this] (EffectFrame::Chunk& chunk) { processChunk (chunk); });
}

void MultibandDevice::processChunk (EffectFrame::Chunk& chunk)
{
    const int numSamples = chunk.numSamples;
    Ramp drives, wet;
    input.fill (drives.data(), numSamples);
    mix.fill (wet.data(), numSamples);

    Ramp whole[2];
    const float* sound[] { chunk.audio[0], chunk.audio[1] };

    if (numBands > 1)
        crossover.process (chunk.audio[0], chunk.audio[1], numSamples);
    else
        for (std::size_t c = 0; c < 2; ++c)
        {
            std::copy_n (chunk.audio[c], numSamples, whole[c].data());
            sound[c] = whole[c].data();
        }

    bool isKeyed = false;

    for (int band = 0; band < numBands; ++band)
        isKeyed = isKeyed || (chunk.sidechain[0] != nullptr && value (band, PerBand::sidechain) >= 0.5f);

    if (isKeyed && numBands > 1)
    {
        if (! wasKeyed)
            keyCrossover.reset();

        keyCrossover.process (chunk.sidechain[0], chunk.sidechain[1], numSamples);
    }

    wasKeyed = isKeyed;

    for (auto* channel : chunk.audio)
        std::fill_n (channel, numSamples, 0.0f);

    for (int band = 0; band < numBands; ++band)
    {
        const bool usesKey = isKeyed && value (band, PerBand::sidechain) >= 0.5f;
        const float* own[] { sound[0], sound[1] };
        const float* key[] { chunk.sidechain[0], chunk.sidechain[1] };

        for (std::size_t c = 0; numBands > 1 && c < 2; ++c)
        {
            own[c] = crossover.band (band, c);
            key[c] = keyCrossover.band (band, c);
        }

        // The input level drives what the band hears of itself, but not what comes from the sidechain.
        Ramp driven[2];

        if (! usesKey)
            for (std::size_t c = 0; c < 2; ++c)
            {
                for (int n = 0; n < numSamples; ++n)
                    driven[c][n] = own[c][n] * drives[n];

                key[c] = driven[c].data();
            }

        addBand (band, chunk, own, key, drives, wet);
    }
}

void MultibandDevice::addBand (int index, EffectFrame::Chunk& chunk, const float* const* own, const float* const* key,
                               const Ramp& drives, const Ramp& wet)
{
    auto& band = bands[(std::size_t) index];
    Ramp reductions[2], gains, audible;
    float* reductionChannels[] { reductions[0].data(), reductions[1].data() };
    band.dynamics.process (key, reductionChannels, chunk.numSamples);
    band.gain.fill (gains.data(), chunk.numSamples);
    band.audible.fill (audible.data(), chunk.numSamples);
    float peak = 0;

    for (std::size_t c = 0; c < 2; ++c)
        for (int n = 0; n < chunk.numSamples; ++n)
        {
            peak = std::max (peak, std::abs (key[c][n]));
            const float changed = drives[n] * gains[n] * fastDbToGain (-reductions[c][n]);
            chunk.audio[c][n] += own[c][n] * audible[n] * (1.0f + wet[n] * (changed - 1.0f));
        }

    band.level.update (peak, chunk.numSamples);
    band.gainChange.store (-reductions[0][chunk.numSamples - 1], std::memory_order_relaxed);
}

double MultibandDevice::settleSeconds() const
{
    float slowest = 0;
    for (int band = 0; band < numBands; ++band) slowest = std::max (slowest, value (band, PerBand::release));
    return settlingReleases * slowest * 0.001 * value (Global::time) * 0.01;
}
}
