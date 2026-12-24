#include "MultibandDevice.h"
#include "dsp/core/FastMath.h"
#include "dsp/dynamics/GainComputer.h"

namespace daw::dsp
{
using namespace multiband;

namespace
{
float slopeOf (float ratio)     { return ratio >= infiniteRatio ? 1.0f : reductionSlope (ratio); }

/** A shelf for the highs with the gain a^2, transparent at 1 and halfway there at its corner. */
StereoSection::Coefficients shelfWith (double a, double g)
{
    constexpr double k = 1.4142135623730951;
    return StereoSection::Coefficients::fromSvf (g * std::sqrt (a), k, a * a, k * a, 1.0);
}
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
    kind = numBands > 1 ? (Kind) (int) value (Global::kind) : Kind::filters;
    latency = kind == Kind::linear ? LinearCrossover::latencyFor (sampleRate) : 0;
    frame.prepare (sampleRate, latency);
    crossover.prepare (sampleRate, maxChunk);
    keyCrossover.prepare (sampleRate, maxChunk);
    if (kind == Kind::linear)
    {
        linear.prepare (sampleRate, maxChunk, numBands);
        linearKey.prepare (sampleRate, maxChunk, numBands, true);
    }
    for (auto& c : corners) c.prepare (sampleRate / shelfInterval, 0.03);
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
    if (kind == Kind::linear) for (auto* c : { &linear, &linearKey }) c->reset();
    for (auto& c : corners) c.snap (c.targetValue());
    shelves = {};
    lowestGain = nextLowestGain = { 1, 1 };
    shelfPhase = 0;
    isFirstShelf = true;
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
        for (auto* c : { &linear, &linearKey })
            c->setFrequencies (std::span (splits).first ((std::size_t) numBands - 1));
        for (std::size_t i = 0; i < corners.size(); ++i) corners[i].setTarget (std::max (20.0f, splits[i]));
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

    const bool isLinear = kind == Kind::linear;

    if (isLinear)
        linear.process (chunk.audio[0], chunk.audio[1], numSamples);
    else if (numBands > 1)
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
        {
            keyCrossover.reset();
            if (isLinear) linearKey.clear();
        }

        if (isLinear) linearKey.process (chunk.sidechain[0], chunk.sidechain[1], numSamples);
        else          keyCrossover.process (chunk.sidechain[0], chunk.sidechain[1], numSamples);
    }

    wasKeyed = isKeyed;

    if (kind != Kind::equalizer)
        for (auto* channel : chunk.audio)
            std::fill_n (channel, numSamples, 0.0f);

    for (int band = 0; band < numBands; ++band)
    {
        const bool usesKey = isKeyed && value (band, PerBand::sidechain) >= 0.5f;
        const float* own[] { sound[0], sound[1] };
        const float* key[] { chunk.sidechain[0], chunk.sidechain[1] };

        for (std::size_t c = 0; numBands > 1 && c < 2; ++c)
        {
            own[c] = isLinear ? linear.band (band, c) : crossover.band (band, c);
            key[c] = isLinear ? linearKey.band (band, c) : keyCrossover.band (band, c);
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

        processBand (band, chunk, own, key, drives, wet);
    }

    if (kind == Kind::equalizer) equalize (chunk);
}

/** Adds the band to the output, or notes its gain for the equalizer. */
void MultibandDevice::processBand (int index, EffectFrame::Chunk& chunk, const float* const* own, const float* const* key,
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
            const float turned = 1.0f + wet[n] * (changed - 1.0f);
            if (kind == Kind::equalizer) bandGains[(std::size_t) index][c][n] = audible[n] * turned;
            else                         chunk.audio[c][n] += own[c][n] * audible[n] * turned;
        }

    band.level.update (peak, chunk.numSamples);
    band.gainChange.store (-reductions[0][chunk.numSamples - 1], std::memory_order_relaxed);
}

/** Turns the whole sound by the gain of the lowest band, and from every split upward by what the next
    band differs. Where all gains are one, the shelves pass the sound as it is. */
void MultibandDevice::equalize (EffectFrame::Chunk& chunk)
{
    // A band that is silent is far down, which is as good as gone.
    constexpr float quietest = 0.001f;

    // Shelves next to each other move against each other, and in between they only agree while neither
    // goes far. This is 60 dB in 10 ms.
    const float farthest = dbToGain ((float) (6000.0 * shelfInterval / sampleRate));

    for (int n = 0; n < chunk.numSamples; ++n)
    {
        if (shelfPhase == 0)
        {
            std::array<double, maxBands - 1> tangents {};
            for (int i = 0; i < numBands - 1; ++i) tangents[(std::size_t) i] = std::tan (pi * std::min (0.45, (double) corners[(std::size_t) i].next() / sampleRate));

            for (std::size_t c = 0; c < 2; ++c)
            {
                auto& gains = shelfGains[c];
                for (std::size_t b = 0; b < (std::size_t) numBands; ++b)
                {
                    const float wanted = std::max (quietest, bandGains[b][c][n]);
                    gains[b] = isFirstShelf ? wanted : std::clamp (wanted, gains[b] / farthest, gains[b] * farthest);
                }

                float below = gains[0];
                lowestGain[c] = nextLowestGain[c];
                nextLowestGain[c] = (double) below;

                for (std::size_t i = 0; i + 1 < (std::size_t) numBands; ++i)
                {
                    const float above = gains[i + 1];
                    auto& shelf = shelves[c][i];
                    shelf.from = shelf.to;
                    shelf.to = above == below ? StereoSection::Coefficients::fromSvf (tangents[i], 1.4142135623730951, 1, 1.4142135623730951, 1)
                                              : shelfWith (std::sqrt ((double) above / (double) below), tangents[i]);
                    if (isFirstShelf) shelf.from = shelf.to;
                    below = above;
                }
                if (isFirstShelf) lowestGain[c] = nextLowestGain[c];
            }
            isFirstShelf = false;
        }

        const double along = (double) shelfPhase / shelfInterval;
        shelfPhase = (shelfPhase + 1) % shelfInterval;

        for (std::size_t c = 0; c < 2; ++c)
        {
            Double2 x ((double) chunk.audio[c][n], 0.0);
            for (std::size_t i = 0; i + 1 < (std::size_t) numBands; ++i)
            {
                auto& s = shelves[c][i];
                x = s.section.process (x, s.from.scaled (1.0 - along) + s.to.scaled (along));
            }
            chunk.audio[c][n] = (float) (x.first() * (lowestGain[c] + along * (nextLowestGain[c] - lowestGain[c])));
        }
    }
}

double MultibandDevice::settleSeconds() const
{
    float slowest = 0;
    for (int band = 0; band < numBands; ++band) slowest = std::max (slowest, value (band, PerBand::release));
    return settlingReleases * slowest * 0.001 * value (Global::time) * 0.01;
}
}
