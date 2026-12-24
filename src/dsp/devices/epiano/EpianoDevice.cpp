#include "dsp/devices/epiano/EpianoDevice.h"
#include "dsp/core/Denormals.h"

namespace daw::dsp
{
using namespace epiano;

EpianoDevice::EpianoDevice()
{
    for (std::size_t i = 0; i < parameterTable.size(); ++i) settings.set (i, parameterTable[i].defaultValue);
}

void EpianoDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    voices.prepare (sampleRate);
    context.voiceRate = voices.voiceRate();
    context.samplesPerTick = voices.voiceSamplesPerTick();
    amplifier.prepare (context.voiceRate);
    reset();
}

void EpianoDevice::reset()
{
    voices.reset();
    settings.snap();
    amplifier.reset();
    tremoloPhase = 0;
    isFirstTick = true;
}

void EpianoDevice::setParameter (std::size_t index, float value)
{
    settings.set (index, value);
    // The lowest keys stop last, most of all when they are let go slowly.
    if (index == damper) tail.store (0.05 + 0.001 * (double) value * 3.2, std::memory_order_relaxed);
}

void EpianoDevice::tick()
{
    const auto share = (float) onePoleCoefficient (0.006, sampleRate / struck::samplesPerTick);
    const auto slowShare = (float) onePoleCoefficient (0.04, sampleRate / struck::samplesPerTick);

    // Moving a pickup past a tine makes a sound by itself, unless it takes its time.
    for (std::size_t i = 0; i < parameterTable.size(); ++i) settings.follow (i, i == pickupPosition || i == pickupDistance ? slowShare : share);
    const auto percent = [this] (Parameter p) { return settings.share (p); };

    context.model = (Model) settings.whole (model);
    context.hardness = percent (hardness);
    context.bell = percent (bell);
    context.wear = percent (wear);
    context.position = percent (pickupPosition);
    context.distance = percent (pickupDistance);
    context.decay = percent (decay);
    context.damperSeconds = settings[damper] * 0.001f;
    context.damperNoise = percent (damperNoise);
    context.keyNoise = percent (keyNoise);
    context.dynamics = percent (velocity);
    context.touch = percent (touch);
    context.width = percent (width);
    context.shift = settings[transpose] + percent (tune);
    context.stretch = percent (stretch);

    const double samples = struck::samplesPerTick * context.voiceRate / sampleRate;
    amplifier.aim (settings[Parameter::drive], settings[Parameter::bass], settings[Parameter::treble], samples, isFirstTick);

    tremoloPhase += (double) settings[tremoloRate] * struck::samplesPerTick / sampleRate;
    tremoloPhase -= std::floor (tremoloPhase);

    // Fades between the kinds of tremolo, because the depth of each is followed by itself.
    const auto kind = (Tremolo) settings.whole (tremolo);
    const float depth = percent (tremoloDepth), wave = 0.5f + 0.5f * (float) std::sin (twoPi * tremoloPhase);
    const float out = settings[level] <= parameterTable[level].min ? 0.0f : dbToGain (settings[level]);
    const std::array<float, 2> away { kind == Tremolo::off ? 0.0f : wave, kind == Tremolo::off ? 0.0f : kind == Tremolo::mono ? wave : 1.0f - wave };

    for (std::size_t side = 0; side < 2; ++side)
    {
        // A tremolo that is switched on takes a moment to get to where it should be.
        const double goal = (double) (out * (1.0f - depth * away[side])), largest = 0.12;
        auto& g = amplifier.gains[side];
        g.aim (isFirstTick ? goal : g.value + std::clamp (goal - g.value, -largest, largest), samples, isFirstTick);
    }

    isFirstTick = false;
}

void EpianoDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;
    voices.process (block, context, settings.whole (Parameter::voices), [this] { tick(); }, [this] (struck::Piece& p, int n) { amplifier.process (p, n); });
}
}
