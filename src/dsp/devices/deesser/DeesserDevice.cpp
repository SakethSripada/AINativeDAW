#include "DeesserDevice.h"
#include "dsp/core/FastMath.h"
#include <utility>

namespace daw::dsp
{
namespace
{
constexpr MeterInfo meterTable[]
{
    { "gainReduction", "Gain Reduction", Unit::decibels },
    { "inputLevel", "Input Level", Unit::decibels },
    { "outputLevel", "Output Level", Unit::decibels },
    { "hiss", "Share of Hiss", Unit::decibels }
};

// Hiss below -60 dB is the room or the preamplifier. Both sides are added up.
constexpr double noisePower = 2.0e-7, soundPower = 2.0e-6;
constexpr double quietest = 1.0e-12;

constexpr int applyTonesEvery = 1024;                // samples; more often would cost more than it is heard

double prewarped (double hz, double sampleRate)     { return fastTanPi (std::min (0.45, hz / sampleRate)); }

// Shelf and bell with the gain a², flat and exactly transparent at a = 1.
StereoSection::Coefficients shelfWith (double a, double g)
{
    constexpr double k = 1.4142135623730951;
    return StereoSection::Coefficients::fromSvf (g * std::sqrt (a), k, a * a, k * a, 1.0);
}

StereoSection::Coefficients bellWith (double a, double g, double k)
{
    return StereoSection::Coefficients::fromSvf (g, k / a, 1.0, k * a, 1.0);
}
}

DeesserDevice::DeesserDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = Parameters::table[i].defaultValue;
}

std::span<const MeterInfo> DeesserDevice::meters() const        { return meterTable; }

float DeesserDevice::meterValue (std::size_t index) const
{
    switch (index)
    {
        case gainReductionMeter:    return reduction.value();
        case inputMeter:            return frame.inputDb();
        case outputMeter:           return frame.outputDb();
        case shareMeter:            return shownShare.load (std::memory_order_relaxed);
        default:                    return 0;
    }
}

void DeesserDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    latency = (int) std::lround (Parameters::lookaheadSeconds[(std::size_t) values[Parameters::lookahead]] * sampleRate);
    frame.prepare (sampleRate, latency);
    highBand.prepare (sampleRate);
    reduction.prepare (sampleRate);
    powerAttack = onePoleCoefficient (0.001, sampleRate);
    powerRelease = onePoleCoefficient (0.015, sampleRate);

    const double updateRate = sampleRate / updateInterval;
    attack = onePoleCoefficient (0.0007, updateRate);
    release = onePoleCoefficient (0.03, updateRate);

    for (auto* s : { &threshold, &range, &modeShares[0], &modeShares[1], &modeShares[2], &modeShares[3] })
        s->prepare (updateRate, 0.02);

    tones.prepare (sampleRate);
    listen.prepare (sampleRate, 0.01);
    lowHz.prepare (updateRate, 0.03);
    highHz.prepare (updateRate, 0.03);
    reset();
}

void DeesserDevice::reset()
{
    applyParameters();

    for (auto* s : { &threshold, &range, &listen, &modeShares[0], &modeShares[1], &modeShares[2], &modeShares[3] })
        s->snap (s->targetValue());

    for (auto* s : { &lowHz, &highHz })
        s->snap (s->targetValue());

    frame.reset();
    highBand.reset();
    reduction.reset();
    highPower = allPower = reductionDb = {};
    shelf = band = {};
    shelfG = 0;
    wholeGain = nextWholeGain = 1;
    tones.reset();
    usesTones = false;
    haveTonesChanged = true;
    toneShare = nextToneShare = 0;
    phase = 0;
    shownShare.store (-60, std::memory_order_relaxed);
    untilTonesShown = 0;
    for (auto& t : shownTones) t = 0;
}

void DeesserDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;
    haveTonesChanged = true;
    applyParameters();
}

void DeesserDevice::applyParameters()
{
    using P = Parameters;
    const float low = values[P::low], high = std::max (values[P::high], low * P::narrowest);
    threshold.setTarget (values[P::threshold]);
    range.setTarget (values[P::range]);
    listen.setTarget (values[P::listen]);
    lowHz.setTarget (low);
    highHz.setTarget (high);

    for (std::size_t i = 0; i < modeShares.size(); ++i)
        modeShares[i].setTarget ((std::size_t) values[P::mode] == i ? 1.0f : 0.0f);

    highBand.setSettings ({ .highPassHz = low, .lowPassHz = high >= 20000.0f ? SidechainFilter::lowPassOff : high });
    frame.setParameters (values[P::mix], values[P::output], values[P::bypass] >= 0.5f);
}

void DeesserDevice::process (Block& block)
{
    frame.process (block, [this] (EffectFrame::Chunk& chunk) { processChunk (chunk); });
}

/** How many dB to take away for the power of the highs and of the whole sound. */
double DeesserDevice::findReduction (double highs, double all)
{
    const double share = 0.5 * fastGainToDb ((float) (highs / all));
    const double presence = std::clamp ((highs - noisePower) / (soundPower - noisePower), 0.0, 1.0);
    const double wanted = presence * std::clamp (share - threshold.next(), 0.0, (double) range.next());
    const double db = reductionDb.next (wanted, attack, release);

    if (db < 1.0e-4 && wanted == 0.0)
        reductionDb.value = 0;                              // exactly nothing until the next S

    shownShare.store ((float) (presence > 0.0 ? share : -60.0), std::memory_order_relaxed);
    return reductionDb.value;
}

/** Works out where the filters have to be a few samples from now. */
void DeesserDevice::updateFilters (double db)
{
    if (lowHz.isMoving() || highHz.isMoving() || shelfG == 0.0)
    {
        const double low = lowHz.next(), high = highHz.next();
        shelfG = prewarped (low * Parameters::shelfCorner, sampleRate);
        bandG = prewarped (std::sqrt (low * high), sampleRate);
        bandK = Parameters::bandWidth * (high - low) / std::sqrt (low * high);
    }

    // Each takes its share of the reduction. A filter without one passes the sound as it is, whatever
    // it remembers, so it can be left out and come back.
    constexpr double octavesPerDb = 0.083048202372184;      // of a, whose square is the gain
    const auto rootOfGain = [db] (float share) { return db == 0.0 || share == 0.0f ? 1.0 : fastExp2 (-db * share * octavesPerDb); };
    const float onShelf = modeShares[Parameters::shelf].next(), onBand = modeShares[Parameters::band].next();
    const double onWhole = rootOfGain (modeShares[Parameters::whole].next());

    usesShelf = onShelf > 0.0f || shelf.isShaping();
    usesBand = onBand > 0.0f || band.isShaping();

    if (usesShelf)
        shelf.moveTo (shelfWith (rootOfGain (onShelf), shelfG));

    if (usesBand)
        band.moveTo (bellWith (rootOfGain (onBand), bandG, bandK));

    wholeGain = nextWholeGain;
    nextWholeGain = onWhole * onWhole;

    // Spectral is let through as far as the S is wanted down, so nothing changes between two of them.
    toneShare = nextToneShare;
    nextToneShare = (double) modeShares[Parameters::spectral].next() * std::min (1.0, db / std::max (1.0, 0.5 * (double) range.targetValue()));
}

/** The delayed sound without what whistles in it. It listens to the sound as it arrives, so that the
    lookahead gives it time. Null while nobody needs it. */
const float* const* DeesserDevice::findTones (EffectFrame::Chunk& chunk)
{
    using P = Parameters;
    const auto& share = modeShares[P::spectral];
    const bool isWanted = share.isMoving() || share.targetValue() > 0.0f || nextToneShare > 0.0;
    if (! isWanted) return usesTones = false, nullptr;

    if (! std::exchange (usesTones, true))
    {
        tones.reset();
        haveTonesChanged = true;
        sinceTonesChanged = applyTonesEvery;
    }

    sinceTonesChanged += chunk.numSamples;
    if (haveTonesChanged && sinceTonesChanged >= applyTonesEvery)
    {
        haveTonesChanged = false;
        sinceTonesChanged = 0;
        const double low = values[P::low], high = std::max (values[P::high], values[P::low] * P::narrowest);
        tones.setSettings ({ 1.8f, 0.5f, values[P::range], 0.001, 0.03 });
        tones.setWeights ([=] (double hz)
        {
            const auto within = [] (double octaves) { return std::clamp (octaves * 3.0 + 0.5, 0.0, 1.0); };
            const double at = std::max (1.0, hz);
            return (float) (within (std::log2 (at / low)) * (high >= 20000.0 ? 1.0 : within (std::log2 (high / at))));
        });
    }

    for (std::size_t c = 0; c < 2; ++c) std::copy_n (chunk.dry[c], chunk.numSamples, smoothed[c].data());
    tones.process (smoothed[0].data(), smoothed[1].data(), chunk.numSamples, chunk.audio[0], chunk.audio[1]);
    return smoothedChannels;
}

void DeesserDevice::processChunk (EffectFrame::Chunk& chunk)
{
    Ramp highs[2];
    float* highChannels[] { highs[0].data(), highs[1].data() };

    for (std::size_t c = 0; c < 2; ++c)
        std::copy_n (chunk.audio[c], chunk.numSamples, highs[c].data());

    highBand.process (highChannels, chunk.numSamples);
    const auto* withoutTones = findTones (chunk);
    double most = 0;

    for (int n = 0; n < chunk.numSamples; ++n)
    {
        const auto power = [n] (const float* left, const float* right) { return (double) left[n] * left[n] + (double) right[n] * right[n]; };
        const double high = highPower.next (power (highChannels[0], highChannels[1]) + quietest, powerAttack, powerRelease);
        const double all = allPower.next (power (chunk.audio[0], chunk.audio[1]) + quietest, powerAttack, powerRelease);

        if (phase == 0)
        {
            const double db = findReduction (high, all);
            most = std::max (most, db);
            updateFilters (db);
        }

        const double along = phase * (1.0 / updateInterval);
        phase = (phase + 1) % updateInterval;

        const Double2 dry (chunk.dry[0][n], chunk.dry[1][n]);
        Double2 wet = dry;

        if (usesShelf)
            wet = shelf.process (wet, along);

        if (usesBand)
            wet = band.process (wet, along);

        wet = wet * (wholeGain + along * (nextWholeGain - wholeGain));

        if (withoutTones != nullptr)
            wet = wet + (Double2 (withoutTones[0][n], withoutTones[1][n]) - dry) * (toneShare + along * (nextToneShare - toneShare));

        const double removedOnly = listen.next();
        wet = wet + ((dry - wet) - wet) * removedOnly;
        chunk.audio[0][n] = (float) wet.first();
        chunk.audio[1][n] = (float) wet.second();
    }

    // Of Spectral, what it finds counts and not how loud the S is.
    if (withoutTones != nullptr)
    {
        const float low = values[Parameters::low], high = std::max (values[Parameters::high], low * Parameters::narrowest);
        const double share = (double) modeShares[Parameters::spectral].targetValue();
        most = (1.0 - share) * most + nextToneShare * (double) tones.mostReductionBetween (low, high);

        if ((untilTonesShown -= chunk.numSamples) <= 0)
        {
            untilTonesShown = showTonesEvery;
            for (std::size_t i = 0; i < numTones; ++i) shownTones[i].store ((float) nextToneShare * tones.reductionAt (toneHz (i)), std::memory_order_relaxed);
        }
    }

    reduction.update ((float) most, chunk.numSamples);
}
}
