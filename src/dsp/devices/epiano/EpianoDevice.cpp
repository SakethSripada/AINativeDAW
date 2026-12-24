#include "dsp/devices/epiano/EpianoDevice.h"
#include "dsp/core/Denormals.h"

namespace daw::dsp
{
using namespace epiano;

EpianoDevice::EpianoDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i) values[i] = parameterTable[i].defaultValue;
}

void EpianoDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    voices.prepare (sampleRate);
    context.voiceRate = voices.voiceRate();
    reset();
}

void EpianoDevice::reset()
{
    voices.reset();
    for (std::size_t i = 0; i < values.size(); ++i) smoothed[i].snap (values[i]);
    for (auto& d : drives) d.reset();
    for (auto& d : dcBlockers) d.prepare (voices.voiceRate());
    for (auto* pair : { &lows, &highs }) for (auto& s : *pair) s.reset();
    tremoloPhase = 0;
    isFirstTick = true;
}

void EpianoDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;
    if (index == damper) tail.store (0.05 + 0.001 * (double) value * 2.2, std::memory_order_relaxed);
}

void EpianoDevice::tick()
{
    const auto share = (float) onePoleCoefficient (0.006, sampleRate / struck::samplesPerTick);
    const auto slowShare = (float) onePoleCoefficient (0.04, sampleRate / struck::samplesPerTick);

    // Moving a pickup past a tine makes a sound by itself, unless it takes its time.
    for (std::size_t i = 0; i < values.size(); ++i) smoothed[i].move (values[i], i == pickupPosition || i == pickupDistance ? slowShare : share);
    const auto percent = [this] (Parameter p) { return smoothed[p].second * 0.01f; };

    context.model = (Model) (int) std::lround (values[model]);
    context.hardness = percent (hardness);
    context.bell = percent (bell);
    context.wear = percent (wear);
    context.position = percent (pickupPosition);
    context.distance = percent (pickupDistance);
    context.decay = percent (decay);
    context.damperSeconds = smoothed[damper].second * 0.001f;
    context.damperNoise = percent (damperNoise);
    context.keyNoise = percent (keyNoise);
    context.dynamics = percent (velocity);
    context.touch = percent (touch);
    context.width = percent (width);
    context.shift = smoothed[transpose].second + percent (tune);
    context.stretch = percent (stretch);

    const double samples = struck::samplesPerTick * context.voiceRate / sampleRate;
    const auto aim = [&] (Gain& g, double goal)
    {
        if (isFirstTick) g.value = goal;
        g.step = (goal - g.value) / samples;
    };
    aim (bass, (double) dbToGain (smoothed[Parameter::bass].second));
    aim (treble, (double) dbToGain (smoothed[Parameter::treble].second));
    aim (drive, (double) dbToGain (smoothed[Parameter::drive].second) - 1.0);

    tremoloPhase += (double) smoothed[tremoloRate].second * struck::samplesPerTick / sampleRate;
    tremoloPhase -= std::floor (tremoloPhase);

    // Fades between the kinds of tremolo, because the depth of each is followed by itself.
    const auto kind = (Tremolo) (int) std::lround (values[tremolo]);
    const float depth = percent (tremoloDepth), wave = 0.5f + 0.5f * (float) std::sin (twoPi * tremoloPhase);
    const float out = smoothed[level].second <= parameterTable[level].min ? 0.0f : dbToGain (smoothed[level].second);
    const std::array<float, 2> away { kind == Tremolo::off ? 0.0f : wave, kind == Tremolo::off ? 0.0f : kind == Tremolo::mono ? wave : 1.0f - wave };

    for (std::size_t side = 0; side < 2; ++side)
    {
        // A tremolo that is switched on takes a moment to get to where it should be.
        const double goal = (double) (out * (1.0f - depth * away[side])), largest = 0.12;
        auto& g = gains[side];
        aim (g, isFirstTick ? goal : g.value + std::clamp (goal - g.value, -largest, largest));
    }

    isFirstTick = false;
}

void EpianoDevice::amplify (struck::Piece& piece, int samples)
{
    const double tangent = pi / context.voiceRate;
    auto low = Shelf::Settings::make (1.0, 1.0, std::tan (250.0 * tangent)), high = Shelf::Settings::make (1.0, 1.0, std::tan (2500.0 * tangent));

    for (std::size_t side = 0; side < 2; ++side)
    {
        auto& audio = side == 0 ? piece.left : piece.right;
        auto g = gains[side], push = drive, boom = bass, shine = treble;

        for (std::size_t i = 0; i < (std::size_t) samples; ++i)
        {
            double x = (double) audio[i];
            low.low = boom.value;
            high.high = shine.value;
            x = highs[side].process (lows[side].process (x, low), high);
            x = dcBlockers[side].process (drives[side].process (x, push.value, Drive::Curve::tube));
            audio[i] = (float) (x * g.value);
            for (auto* each : { &g, &push, &boom, &shine }) each->value += each->step;
        }

        gains[side] = g;
    }

    for (auto* each : { &drive, &bass, &treble }) each->value += each->step * samples;
}

void EpianoDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;
    voices.process (block, context, (int) std::lround (values[Parameter::voices]), [this] { tick(); }, [this] (struck::Piece& p, int n) { amplify (p, n); });
}
}
