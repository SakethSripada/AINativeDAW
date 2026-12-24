#include "dsp/devices/mallet/MalletDevice.h"
#include "dsp/core/Denormals.h"

namespace daw::dsp
{
using namespace mallet;

MalletDevice::MalletDevice()
{
    for (std::size_t i = 0; i < parameterTable.size(); ++i) settings.set (i, parameterTable[i].defaultValue);
    updateTail();
}

void MalletDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    voices.prepare (sampleRate);
    context.voiceRate = voices.voiceRate();
    context.samplesPerTick = voices.voiceSamplesPerTick();
    reset();
}

void MalletDevice::reset()
{
    voices.reset();
    settings.snap();
    for (auto& b : body) b.clear();
    for (auto& d : dcBlockers) d.prepare (context.voiceRate, 12.0);
    bodyModel = -1;
    motorPhase = 0;
    nextMotorGain = 1;
    isFirstTick = true;
}

void MalletDevice::setParameter (std::size_t index, float value)
{
    settings.set (index, value);
    updateTail();
}

/** How long the lowest keys that such an instrument has can be heard after they are let go. */
void MalletDevice::updateTail()
{
    if (settings.whole (ring) == 0) return tail.store (0.05 + (double) settings.goal (release) * 0.001 * 1.6, std::memory_order_relaxed);

    const auto& b = buildOf (settings.whole (model));
    double longest = b.shape == Shape::string ? b.seconds * 2.0 : 0.0;
    if (b.shape != Shape::string) for (auto& m : b.modes) longest = std::max (longest, (double) m.seconds);
    tail.store (std::min (60.0, 1.9 * longest * std::exp2 (b.shorter) * (double) settings.goal (decay) * 0.01), std::memory_order_relaxed);
}

void MalletDevice::tuneBody()
{
    if (std::exchange (bodyModel, context.model) == context.model) return;
    const auto& b = buildOf (context.model);

    for (auto& bank : body)
    {
        bank.use (8);
        for (std::size_t m = 0; m < b.body.size(); ++m)
        {
            // At its own pitch each mode is as loud as its level says, whatever its width.
            const auto& mode = b.body[m];
            const double width = std::max (1.0, (double) mode.width);
            bank.set ((int) m, std::max (20.0, mode.hz), 6.9078 / (pi * width), (double) mode.level * twoPi * width / context.voiceRate, context.voiceRate);
        }
    }
}

void MalletDevice::tick()
{
    settings.follow ((float) onePoleCoefficient (0.006, sampleRate / struck::samplesPerTick));

    context.model = settings.whole (model);
    context.isRinging = settings.whole (ring) == 1;
    context.hardness = settings.share (hardness);
    context.position = settings.share (position);
    context.noise = settings.share (noise);
    context.decay = settings.share (decay);
    context.tone = settings.share (tone);
    context.stiffness = settings.share (stiffness);
    context.releaseSeconds = settings[release] * 0.001f;
    context.dynamics = settings.share (velocity);
    context.touch = settings.share (touch);
    context.width = settings.share (width);
    context.shift = settings[transpose] + settings.share (tune);
    tuneBody();

    const double samples = struck::samplesPerTick * context.voiceRate / sampleRate;
    motorPhase += (double) settings[motorRate] * struck::samplesPerTick / sampleRate;
    motorPhase -= std::floor (motorPhase);
    context.motorGain = nextMotorGain;
    nextMotorGain = 1.0f - settings.share (motorDepth) * (0.5f - 0.5f * (float) std::cos (twoPi * motorPhase));
    context.motorStep = (nextMotorGain - context.motorGain) / (float) samples;

    bodyShare.aim (4.0 * (double) settings.share (Parameter::body), samples, isFirstTick);
    gain.aim (settings[level] <= parameterTable[level].min ? 0.0 : (double) dbToGain (settings[level]), samples, isFirstTick);
    isFirstTick = false;
}

void MalletDevice::resonate (struck::Piece& piece, int samples)
{
    for (std::size_t side = 0; side < 2; ++side)
    {
        auto& audio = side == 0 ? piece.left : piece.right;

        for (int i = 0; i < samples; ++i)
        {
            const auto x = (float) dcBlockers[side].process ((double) audio[(std::size_t) i]);
            audio[(std::size_t) i] = (x + body[side].step (x) * (float) (bodyShare.value + bodyShare.step * i)) * (float) (gain.value + gain.step * i);
        }
    }

    bodyShare.advance (samples);
    gain.advance (samples);
    context.motorGain += context.motorStep * (float) samples;
}

void MalletDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;
    voices.process (block, context, settings.whole (Parameter::voices), [this] { tick(); }, [this] (struck::Piece& p, int n) { resonate (p, n); });
}
}
