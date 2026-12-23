#include "CompressorDevice.h"
#include "dsp/core/Denormals.h"
#include "dsp/core/FastMath.h"
#include "dsp/dynamics/GainComputer.h"

namespace daw::dsp
{
namespace
{
enum Meter { gainReductionMeter, inputMeter, outputMeter };

constexpr MeterInfo meterTable[]
{
    { "gainReduction", "Gain Reduction", Unit::decibels },
    { "inputLevel", "Input Level", Unit::decibels },
    { "outputLevel", "Output Level", Unit::decibels }
};

constexpr double longestHold = 0.05;
constexpr float quietest = 1.0e-6f;                 // -120 dB, the floor of the detector
constexpr float mostExpansionDb = 24.0f;            // a limit on upward expansion
constexpr float steepestFeedbackSlope = 0.95f;      // 20:1, where a feedback detector stops getting faster

float peakOf (const float* left, const float* right, int numSamples)
{
    float peak = 0;

    for (int n = 0; n < numSamples; ++n)
        peak = std::max (peak, std::max (std::abs (left[n]), std::abs (right[n])));

    return peak;
}
}

std::unique_ptr<Processor> CompressorDevice::create()       { return std::make_unique<CompressorDevice>(); }

CompressorDevice::CompressorDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = Parameters::table[i].defaultValue;
}

std::span<const MeterInfo> CompressorDevice::meters() const     { return meterTable; }

float CompressorDevice::meterValue (std::size_t index) const
{
    switch (index)
    {
        case gainReductionMeter:    return reduction.value();
        case inputMeter:            return gainToDb (inputLevel.value());
        case outputMeter:           return gainToDb (outputLevel.value());
        default:                    return 0;
    }
}

void CompressorDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    latency = (int) std::lround (Parameters::lookaheadSeconds[(std::size_t) values[Parameters::lookahead]] * sampleRate);

    for (auto* s : smooth.all())
        s->prepare (sampleRate, 0.02);

    smooth.listen.prepare (sampleRate, 0.01);
    filter.prepare (sampleRate);
    ballistics.prepare (sampleRate);
    bypass.prepare (sampleRate, maxChunk, latency);
    listenDelay.prepare (latency, maxChunk);

    for (auto& c : channels)
        c.hold.prepare ((int) std::ceil (longestHold * sampleRate) + latency + 1);

    for (auto* m : { &reduction, &inputLevel, &outputLevel })
        m->prepare (sampleRate);

    reset();
}

void CompressorDevice::reset()
{
    applyParameters();

    for (auto* s : smooth.all())
        s->snap (s->targetValue());

    filter.reset();
    bypass.reset();
    listenDelay.reset();

    for (auto& c : channels)
    {
        c.meanSquare = 0;
        c.hold.reset();
        c.ballistics.reset();
    }

    isSharingGain = true;

    for (auto* m : { &reduction, &inputLevel, &outputLevel })
        m->reset();
}

void CompressorDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;
    applyParameters();
}

void CompressorDevice::applyParameters()
{
    using P = Parameters;
    const auto isOn = [this] (P::Index i) { return values[i] >= 0.5f; };
    const auto style = (P::Style) (int) values[P::style];
    const float slope = values[P::ratio] >= P::infiniteRatio ? 1.0f : reductionSlope (values[P::ratio]);

    smooth.threshold.setTarget (values[P::threshold]);
    smooth.slope.setTarget (slope);
    smooth.knee.setTarget (values[P::knee]);
    smooth.range.setTarget (values[P::range]);
    smooth.stereoLink.setTarget (values[P::stereoLink] * 0.01f);
    smooth.mix.setTarget (values[P::mix] * 0.01f);
    smooth.output.setTarget (dbToGain (values[P::output]));
    smooth.listen.setTarget (isOn (P::sidechainListen) ? 1.0f : 0.0f);
    smooth.rmsShare.setTarget (style == P::glue ? 1.0f : (style == P::punch ? 0.0f : values[P::detector] * 0.01f));

    const float atFullScale = std::min (slope * amountOver (0.0f, values[P::threshold], values[P::knee]), values[P::range]);
    const float automatic = isOn (P::autoMakeup) ? 0.5f * std::max (atFullScale, -mostExpansionDb) : 0.0f;
    smooth.makeup.setTarget (values[P::makeup] + automatic);

    ballistics.shape = style == P::punch ? Ballistics::Attack::late : Ballistics::Attack::exponential;
    ballistics.doesReleaseGrow = style == P::opto;
    ballistics.isReleaseAutomatic = isOn (P::autoRelease);
    ballistics.setAttack (values[P::attack] * 0.001, sampleRate);
    ballistics.setRelease (ballistics.isReleaseAutomatic ? Ballistics::Settings::automaticFastRelease : values[P::release] * 0.001, sampleRate);

    // The reduction must also last through the lookahead, or it would let go before the sound does.
    holdWindow = 1 + (int) std::lround (values[P::hold] * 0.001 * sampleRate) + latency;
    rmsCoefficient = onePoleCoefficient (values[P::rmsTime] * 0.001, sampleRate);

    filter.setSettings ({ values[P::sidechainHighPass], values[P::sidechainLowPass], values[P::sidechainBellFrequency],
                          values[P::sidechainBellGain], values[P::sidechainBellQ] });
    bypass.setBypassed (isOn (P::bypass));
}

void CompressorDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;
    mostReduction = 0;

    for (int start = 0; start < block.numSamples; start += maxChunk)
    {
        float* audio[] { block.left + start, block.right + start };
        const float* sidechain[] { nullptr, nullptr };

        if (block.sidechainLeft != nullptr && block.sidechainRight != nullptr)
        {
            sidechain[0] = block.sidechainLeft + start;
            sidechain[1] = block.sidechainRight + start;
        }

        processChunk (audio, sidechain, std::min (maxChunk, block.numSamples - start));
    }

    reduction.update (mostReduction, block.numSamples);
}

void CompressorDevice::processChunk (float* const* audio, const float* const* sidechain, int numSamples)
{
    Ramp detected[2], gainDb[2];
    float* detectedChannels[] { detected[0].data(), detected[1].data() };
    float* gainChannels[] { gainDb[0].data(), gainDb[1].data() };
    const bool isExternal = values[Parameters::sidechainExternal] >= 0.5f;

    for (std::size_t c = 0; c < 2; ++c)
    {
        for (int n = 0; n < numSamples; ++n)
            audio[c][n] = isUsable (audio[c][n]) ? audio[c][n] : 0.0f;

        // With nothing routed to it, an external sidechain is silent and the sound passes unchanged.
        for (int n = 0; n < numSamples; ++n)
        {
            const float x = ! isExternal ? audio[c][n] : (sidechain[c] != nullptr ? sidechain[c][n] : 0.0f);
            detected[c][n] = isUsable (x) ? x : 0.0f;
        }
    }

    inputLevel.update (peakOf (audio[0], audio[1], numSamples), numSamples);
    bypass.capture (audio[0], audio[1], numSamples);
    filter.process (detectedChannels, numSamples);
    listenDelay.push (detectedChannels[0], detectedChannels[1], numSamples);

    updateSharing (measure (gainChannels, detectedChannels, numSamples));
    computeGains (gainChannels, numSamples);

    Ramp mix, output;
    smooth.mix.fill (mix.data(), numSamples);
    smooth.output.fill (output.data(), numSamples);

    for (std::size_t c = 0; c < 2; ++c)
    {
        const float* dry = bypass.dry (c);

        for (int n = 0; n < numSamples; ++n)
            audio[c][n] = output[n] * dry[n] * (1.0f + mix[n] * (fastDbToGain (gainDb[c][n]) - 1.0f));
    }

    if (smooth.listen.isMoving() || smooth.listen.targetValue() > 0.0f)
        for (int n = 0; n < numSamples; ++n)
        {
            const float amount = smooth.listen.next();

            for (std::size_t c = 0; c < 2; ++c)
                audio[c][n] += amount * (listenDelay.delayed (c)[n] - audio[c][n]);
        }

    outputLevel.update (peakOf (audio[0], audio[1], numSamples), numSamples);
    bypass.apply (audio[0], audio[1], numSamples);
}

bool CompressorDevice::measure (float* const* levels, const float* const* detected, int numSamples)
{
    Ramp rmsShare, link;
    const bool isFullyLinked = ! smooth.stereoLink.isMoving() && smooth.stereoLink.targetValue() == 1.0f;
    smooth.stereoLink.fill (link.data(), numSamples);
    const bool isPeakOnly = ! smooth.rmsShare.isMoving() && smooth.rmsShare.targetValue() == 0.0f;
    smooth.rmsShare.fill (rmsShare.data(), numSamples);

    for (std::size_t c = 0; c < channels.size(); ++c)
    {
        Ramp power;
        double meanSquare = channels[c].meanSquare;

        for (int n = 0; n < numSamples; ++n)
        {
            const double x = detected[c][n];
            meanSquare += rmsCoefficient * (x * x - meanSquare);
            power[n] = (float) meanSquare;
        }

        channels[c].meanSquare = meanSquare;

        for (int n = 0; n < numSamples; ++n)
            levels[c][n] = fastGainToDb (std::max (std::abs (detected[c][n]), quietest));

        if (! isPeakOnly)
            for (int n = 0; n < numSamples; ++n)
            {
                const float rms = 0.5f * fastGainToDb (std::max (power[n], quietest * quietest));
                levels[c][n] += rmsShare[n] * (rms - levels[c][n]);
            }
    }

    for (int n = 0; n < numSamples; ++n)
    {
        const float left = levels[0][n], right = levels[1][n], louder = std::max (left, right);
        levels[0][n] = left + link[n] * (louder - left);
        levels[1][n] = right + link[n] * (louder - right);
    }

    return isFullyLinked;
}

/** Fully linked channels get the same gain, so it's worked out once. */
void CompressorDevice::updateSharing (bool isFullyLinked)
{
    if (! isFullyLinked && isSharingGain)
        channels[1].copyGainState (channels[0]);

    isSharingGain = isFullyLinked && (isSharingGain || channels[0].ballistics.hasConvergedWith (channels[1].ballistics));
}

/** Replaces each level with the gain in dB it calls for. */
void CompressorDevice::computeGains (float* const* levels, int numSamples)
{
    Ramp threshold, slope, knee, range, makeup;
    smooth.threshold.fill (threshold.data(), numSamples);
    smooth.slope.fill (slope.data(), numSamples);
    smooth.knee.fill (knee.data(), numSamples);
    smooth.range.fill (range.data(), numSamples);
    smooth.makeup.fill (makeup.data(), numSamples);
    const bool isFeedback = (int) values[Parameters::style] == Parameters::glue;

    for (std::size_t c = 0; c < channels.size(); ++c)
    {
        if (c == 1 && isSharingGain)
        {
            std::copy_n (levels[0], numSamples, levels[1]);
            break;
        }

        auto& channel = channels[c];
        Ramp over;

        for (int n = 0; n < numSamples; ++n)
        {
            // Limiting how far over the level counts, rather than the reduction, leaves the
            // sign of the slope out of the smoothing that follows.
            const float most = slope[n] < 0.0f ? std::min (range[n], mostExpansionDb) : range[n];
            const float limit = most / std::max (std::abs (slope[n]), 1.0e-4f);
            over[n] = std::min (limit, amountOver (levels[c][n], threshold[n], knee[n]));
        }

        for (int n = 0; n < numSamples; ++n)
        {
            const double target = channel.hold.push (over[n], holdWindow);
            double attackRate = 1, releaseRate = 1;

            if (isFeedback && slope[n] > 0.0f)
            {
                const float s = std::min (slope[n], steepestFeedbackSlope);
                const float outputDb = levels[c][n] - slope[n] * (float) channel.ballistics.current();
                releaseRate = feedbackRate (outputDb, threshold[n], knee[n], s);

                // Relative to the rate above the knee, so that the attack setting means the same in every style.
                attackRate = releaseRate * (1.0f - s);
            }

            const float reductionDb = slope[n] * (float) channel.ballistics.next (target, ballistics, attackRate, releaseRate);
            mostReduction = std::max (mostReduction, reductionDb);
            levels[c][n] = makeup[n] - reductionDb;
        }
    }
}
}
