#include "dsp/synth/UnisonOscillator.h"
#include "dsp/core/Math.h"

namespace daw::dsp
{
namespace
{
constexpr double cycle = 4294967296.0;

std::uint32_t toPhase (double cycles)       { return (std::uint32_t) (std::int64_t) ((cycles - std::floor (cycles)) * cycle); }
}

void UnisonOscillator::start (const Config& config, float phase, float randomAmount, Random& random)
{
    settings = config;
    hasStarted = false;

    for (auto& copy : copies)
        copy.phase = toPhase ((double) phase + (double) (randomAmount * random.unipolar()));
}

void UnisonOscillator::startFrom (const UnisonOscillator& other, const Config& config, Random& random)
{
    start (config, 0.0f, 1.0f, random);

    for (std::size_t i = 0; i < (std::size_t) std::min (config.copies, other.settings.copies); ++i)
        copies[i].phase = other.copies[i].phase;

    copies[center()].phase = other.copies[other.center()].phase;
}

void UnisonOscillator::updateSpread (const Spread& wanted)
{
    spread = wanted;
    layout.arrange (settings.copies, wanted);

    if (const auto c = center(); c > 0)
    {
        layout.ratio[c] = 1;
        layout.left[c] = layout.right[c] = layout.place[c] = 0;
    }
}

void UnisonOscillator::setTarget (const Target& target, double sampleRate, double limitHz, int samples, bool hasArrived)
{
    const auto count = numKept();
    const bool isFirst = ! hasStarted;
    const bool isSame = ! isFirst && target.hz == lastTarget.hz && target.gainLeft == lastTarget.gainLeft && target.gainRight == lastTarget.gainRight
                         && target.position == lastTarget.position && target.warp == lastTarget.warp && target.bandwidth == lastTarget.bandwidth
                         && target.spread == lastTarget.spread;

    if (isSame && isSteady)
        return;

    if (isFirst || target.spread != spread)
        updateSpread (target.spread);

    if (hasArrived && ! isFirst)
    {
        for (std::size_t n = 0; n < count; ++n)
        {
            const auto phase = copies[n].phase;
            copies[n] = targets[n];
            copies[n].phase = phase;
        }

        fadingLevel = -1;
    }

    const int lastFrame = settings.table->numFrames() - 1;
    double fastest = 0;
    WarpBandwidth widest;

    for (std::size_t n = 0; n < count; ++n)
    {
        auto& aim = targets[n];
        const double cyclesPerSample = std::min (0.45, target.hz * (double) layout.ratio[n] / sampleRate);
        const float warp = std::clamp (target.warp + target.spread.warp * layout.place[n] * 0.5f, 0.0f, 1.0f);

        aim = {};
        aim.increment = (std::uint32_t) std::llround (cyclesPerSample * cycle);
        aim.gainLeft = target.gainLeft * layout.left[n];
        aim.gainRight = target.gainRight * layout.right[n];
        aim.position = std::clamp (target.position + target.spread.position * layout.place[n] * 0.5f, 0.0f, 1.0f) * (float) lastFrame;
        aim.shape = warpShape (settings.warp, warp, limitHz / std::max (1.0, cyclesPerSample * sampleRate));

        fastest = std::max (fastest, cyclesPerSample);

        const auto bandwidth = warpBandwidth (settings.warp, aim.shape);
        widest = { std::max (widest.factor, bandwidth.factor), std::max (widest.margin, bandwidth.margin) };
    }

    // Levels are an octave apart but only a third of that is needed to stay both bright and
    // clean. The rest is slack that keeps vibrato from flipping between two levels.
    const double sweepHz = fastest * sampleRate * widest.factor * target.bandwidth;
    const double levelLimit = limitHz - widest.margin * sampleRate;
    int wantedLevel = Wavetable::levelFor (sweepHz, levelLimit);

    if (! isFirst && wantedLevel < level)
        wantedLevel = std::min (level, Wavetable::levelFor (sweepHz * 1.1, levelLimit));

    if (isFirst)
    {
        for (std::size_t n = 0; n < count; ++n)
        {
            const auto phase = copies[n].phase;
            copies[n] = targets[n];
            copies[n].phase = phase;
        }

        level = wantedLevel;
        fadingLevel = -1;
        hasStarted = isSteady = true;
        lastTarget = target;
        return;
    }

    const float perSample = 1.0f / (float) samples;

    if (wantedLevel != level && fadingLevel < 0)
    {
        fadingLevel = level;
        level = wantedLevel;

        for (std::size_t n = 0; n < count; ++n)
        {
            fadingLeft[n] = copies[n].gainLeft;
            fadingRight[n] = copies[n].gainRight;
        }
    }

    if (fadingLevel >= 0)
        for (std::size_t n = 0; n < count; ++n)
        {
            fadingLeftStep[n] = -fadingLeft[n] * perSample;
            fadingRightStep[n] = -fadingRight[n] * perSample;
        }

    for (std::size_t n = 0; n < count; ++n)
    {
        auto& copy = copies[n];
        const auto& aim = targets[n];
        copy.incrementStep = (std::int32_t) (((std::int64_t) aim.increment - (std::int64_t) copy.increment) / samples);
        copy.gainLeftStep = (aim.gainLeft - copy.gainLeft) * perSample;
        copy.gainRightStep = (aim.gainRight - copy.gainRight) * perSample;
        copy.positionStep = (aim.position - copy.position) * perSample;
        copy.shapeStep = (aim.shape - copy.shape) * perSample;
    }

    isSteady = isSame && hasArrived && fadingLevel < 0;
    lastTarget = target;
}

void UnisonOscillator::render (const OscillatorOutput& output, OscillatorKernel kernel)
{
    const auto n = (std::uint32_t) output.numSamples;
    const auto length = (float) output.numSamples;
    const auto view = settings.table->level (level);

    for (std::size_t i = 0; i < numKept(); ++i)
    {
        auto& copy = copies[i];

        if (fadingLevel >= 0)
        {
            Copy old = copy, fresh = copy;
            old.gainLeft = fadingLeft[i];
            old.gainRight = fadingRight[i];
            old.gainLeftStep = fadingLeftStep[i];
            old.gainRightStep = fadingRightStep[i];
            fresh.gainLeft -= old.gainLeft;
            fresh.gainRight -= old.gainRight;
            fresh.gainLeftStep -= old.gainLeftStep;
            fresh.gainRightStep -= old.gainRightStep;
            kernel (settings.table->level (fadingLevel), settings.warp, old, output);
            kernel (view, settings.warp, fresh, output);
            fadingLeft[i] += fadingLeftStep[i] * length;
            fadingRight[i] += fadingRightStep[i] * length;
        }
        else if (copy.gainLeft != 0.0f || copy.gainRight != 0.0f || copy.gainLeftStep != 0.0f || copy.gainRightStep != 0.0f)
        {
            kernel (view, settings.warp, copy, output);
        }

        copy.phase = copy.phaseAfter (n);
        copy.increment += n * (std::uint32_t) copy.incrementStep;
        copy.gainLeft += copy.gainLeftStep * length;
        copy.gainRight += copy.gainRightStep * length;
        copy.position += copy.positionStep * length;
        copy.shape += copy.shapeStep * length;
    }
}

void UnisonOscillator::renderCenter (const OscillatorOutput& output, float gain, float gainStep, OscillatorKernel kernel) const
{
    Copy pass = copies[0];
    pass.gainLeft = gain;
    pass.gainLeftStep = gainStep;
    pass.gainRight = pass.gainRightStep = 0;
    kernel (settings.table->level (level), settings.warp, pass, output);
}

void UnisonOscillator::skip (int samples)
{
    const auto n = (std::uint32_t) samples;

    for (std::size_t i = 0; i < numKept(); ++i)
    {
        copies[i].phase = copies[i].phaseAfter (n);
        copies[i].increment += n * (std::uint32_t) copies[i].incrementStep;
    }
}
}
