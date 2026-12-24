#include "dsp/core/Math.h"
#include "dsp/devices/wavetable/Voice.h"
#include "dsp/synth/FactoryTables.h"

/** The part of a voice that makes its raw sound: two oscillators, a sub and noise, which can
    modulate each other. */
namespace daw::dsp::wavetable
{
namespace
{
namespace d = destination;
namespace p = parameter;

constexpr double changeFadeSeconds = 0.010;

// At full depth: two cycles of phase, or a frequency swing of eight times the pitch.
constexpr float phaseDepth = 2, frequencyDepth = 8;

int roundedUp (int samples)         { return (samples + 7) & ~7; }

float depthFor (ModMode mode, float amount)
{
    switch (mode)
    {
        case ModMode::phase:        return amount * amount * phaseDepth;
        case ModMode::frequency:    return amount * amount * frequencyDepth;
        case ModMode::amplitude:
        case ModMode::ring:         return amount;
        case ModMode::off:          break;
    }

    return 0;
}
}

void Voice::findModulators()
{
    isModulating.fill (false);

    const auto mark = [this] (const Part& part)
    {
        if (part.config.isOn && part.config.modMode != ModMode::off)
            isModulating[part.config.modulator] = true;
    };

    for (std::size_t i = 0; i < (std::size_t) numOscillators; ++i)
    {
        mark (sources[i].current);

        if (sources[i].fadeRemaining > 0)
            mark (sources[i].previous);
    }
}

void Voice::startSources (const VoiceContext& c)
{
    const auto& patch = *c.patch;

    for (std::size_t i = 0; i < sources.size(); ++i)
    {
        auto& s = sources[i];
        const bool isLoop = i == noise;
        const bool isOscillator = i < (std::size_t) numOscillators;
        const float phase = isOscillator ? patch.value (p::of ((int) i, p::phase)) / 360.0f : 0.0f;
        const float randomness = isOscillator ? patch.value (p::of ((int) i, p::randomPhase)) * 0.01f : isLoop ? 1.0f : 0.0f;

        s.fadeRemaining = 0;
        s.current.config = c.sources[i];
        s.current.userTable = isOscillator ? c.userTables[i] : UserTable::Ref();
        s.current.swing = 0;
        s.current.oscillator.start (c.sources[i].oscillator, phase, randomness, random);
    }
}

/** What a source should be doing at the end of the ramp, before other sources modulate it. */
UnisonOscillator::Target Voice::sourceTarget (const VoiceContext& c, std::size_t index)
{
    const auto& patch = *c.patch;
    const double pitch = glide.valueAfter (planned) + (double) (c.bendSemitones + heard.bend + destinations[d::pitch]);
    auto& levelGain = sourceGains[index];
    UnisonOscillator::Target t;

    if (index == subOscillator)
    {
        static constexpr float frames[] { FactoryTables::sine, FactoryTables::triangle, FactoryTables::saw, FactoryTables::square };
        t.hz = pitchToHz (pitch + 12.0 * patch.whole (p::subOctave));
        t.gainLeft = t.gainRight = levelGain (destinations[d::subLevel]);
        t.position = frames[patch.whole (p::subWave)] / 3.0f;
        return t;
    }

    if (index == noise)
    {
        // Two copies of the loop, far apart in time and one on each side, make stereo noise.
        const double tracking = (double) patch.value (p::noiseTracking) * 0.01;
        const int loopLength = 1 << c.sources[noise].oscillator.table->level (0).lengthLog2;
        t.hz = FactoryTables::noiseRate / loopLength * std::exp2 (tracking * (pitch - 60.0) / 12.0);
        t.gainLeft = t.gainRight = levelGain (destinations[d::noiseLevel]);
        t.spread.stereo = 1;
        return t;
    }

    const int i = (int) index;
    const auto at = [&] (d::Oscillator which) { return destinations[(std::size_t) d::of (i, which)]; };
    const float gain = levelGain (at (d::level)), side = at (d::pan) * 0.01f;
    const float angle = (side + 1.0f) * (float) (pi / 4);

    t.hz = pitchToHz (pitch + (double) destinations[(std::size_t) (d::oscillatorPitch + i)] + 12.0 * patch.whole (p::of (i, p::octave))
                       + patch.whole (p::of (i, p::semitones)) + 0.01 * (double) at (d::fine));
    t.gainLeft = side == 0.0f ? gain : gain * std::cos (angle) * std::numbers::sqrt2_v<float>;
    t.gainRight = side == 0.0f ? gain : gain * std::sin (angle) * std::numbers::sqrt2_v<float>;
    t.position = at (d::position) * 0.01f;
    t.warp = at (d::warp) * 0.01f;
    t.spread = { at (d::detune), patch.value (p::of (i, p::detuneCurve)), at (d::blend) * 0.01f, at (d::spread) * 0.01f,
                 patch.value (p::of (i, p::positionSpread)) * 0.01f, patch.value (p::of (i, p::warpSpread)) * 0.01f };
    return t;
}

void Voice::updateSources (const VoiceContext& c, bool isFirst, bool hasArrived)
{
    const int voiceSamples = planned * c.oversampling;
    const int fadeLengthInSamples = std::max (samplesPerTick, (int) (changeFadeSeconds * c.sampleRate));

    for (std::size_t i = 0; i < sources.size(); ++i)
    {
        auto& s = sources[i];

        if (s.fadeRemaining == 0 && s.current.config != c.sources[i])
        {
            s.previous = s.current;
            s.current.config = c.sources[i];

            if (i < c.userTables.size())
                s.current.userTable = c.userTables[i];

            s.current.oscillator.startFrom (s.previous.oscillator, c.sources[i].oscillator, random);
            s.fadeRemaining = fadeLengthInSamples;
        }
    }

    findModulators();
    std::array<UnisonOscillator::Target, numSoundSources> targets;

    for (std::size_t i = 0; i < sources.size(); ++i)
        if (isNeeded (i, sources[i].current) || (sources[i].fadeRemaining > 0 && isNeeded (i, sources[i].previous)))
            targets[i] = sourceTarget (c, i);

    for (std::size_t i = 0; i < sources.size(); ++i)
    {
        auto& s = sources[i];
        const float faded = (float) std::max (0, s.fadeRemaining - planned) / (float) fadeLengthInSamples;

        if (i < (std::size_t) numOscillators)
        {
            const float depth = depthFor (s.current.config.modMode, destinations[(std::size_t) d::of ((int) i, d::modAmount)] * 0.01f);

            if (isFirst)
                modulationDepth[i].jump (depth);
            else
                modulationDepth[i].aim (depth, voiceSamples, hasArrived);
        }

        const bool hasJustChanged = s.fadeRemaining == fadeLengthInSamples;

        const auto update = [&] (Part& part, float share)
        {
            if (! isNeeded (i, part))
                return;

            auto t = targets[i];
            const float scale = part.config.isOn ? share : 0.0f;
            t.gainLeft *= scale;
            t.gainRight *= scale;

            if (i < (std::size_t) numOscillators && part.config.isOn)
            {
                const double depth = (double) std::max (modulationDepth[i].value, modulationDepth[i].target);
                const double ratio = std::min (16.0, targets[part.config.modulator].hz / t.hz);

                // The widest swing of the read speed, which decides how bright the table may be.
                if (part.config.modMode == ModMode::phase)
                    t.bandwidth = 1.0 + twoPi * depth * ratio;
                else if (part.config.modMode == ModMode::frequency)
                    t.bandwidth = 1.0 + depth;
            }

            const auto aim = [&] (const UnisonOscillator::Target& target)
            {
                part.oscillator.setTarget (target, c.voiceRate(), c.harmonicLimitHz, voiceSamples, hasArrived);
            };

            // The first target is taken at once, so a part that is fading in needs one of silence.
            if (hasJustChanged && &part == &s.current)
            {
                auto silent = t;
                silent.gainLeft = silent.gainRight = 0;
                aim (silent);
            }

            aim (t);
        };

        update (s.current, 1.0f - faded);

        if (s.fadeRemaining > 0)
            update (s.previous, faded);
    }
}

void Voice::renderModulators (const VoiceContext& c, Modulators& output, int voiceSamples) const
{
    const auto fadeLengthInSamples = (float) std::max (samplesPerTick, (int) (changeFadeSeconds * c.sampleRate));

    for (std::size_t i = 0; i < sources.size(); ++i)
    {
        if (! isModulating[i])
            continue;

        const auto& s = sources[i];
        auto& piece = output[i];
        piece.clear();
        const OscillatorOutput out { piece.left, piece.right, voiceSamples, nullptr };

        if (s.fadeRemaining == 0)
        {
            s.current.oscillator.renderCentre (out, 1.0f, 0.0f, c.oscillatorKernel);
            continue;
        }

        const float faded = (float) s.fadeRemaining / fadeLengthInSamples;
        const float step = 1.0f / (fadeLengthInSamples * (float) c.oversampling);
        s.current.oscillator.renderCentre (out, 1.0f - faded, step, c.oscillatorKernel);
        s.previous.oscillator.renderCentre (out, faded, -step, c.oscillatorKernel);
    }
}

void Voice::renderPart (const VoiceContext& c, std::size_t index, Part& part, const Modulators& modulators, VoiceBuffers& buffers, int voiceSamples)
{
    if (! part.config.isOn)
    {
        part.oscillator.skip (voiceSamples);
        return;
    }

    const auto mode = part.config.modMode;
    const float* modulator = modulators[part.config.modulator].left;
    const Ramp depth = index < (std::size_t) numOscillators ? modulationDepth[index] : Ramp();
    const int rounded = roundedUp (voiceSamples);
    float offset[pieceRoom];

    if (mode == ModMode::phase)
    {
        for (int i = 0; i < rounded; ++i)
            offset[i] = modulator[i] * (depth.value + depth.step * (float) i);
    }
    else if (mode == ModMode::frequency)
    {
        const float speed = (float) part.oscillator.increment() * 0x1p-32f;
        float swing = 0;

        for (int i = 0; i < voiceSamples; ++i)
        {
            offset[i] = (float) part.swing + swing;
            swing += modulator[i] * speed * (depth.value + depth.step * (float) i);
        }

        std::fill (offset + voiceSamples, offset + rounded, 0.0f);
        part.swing += (double) swing;
        part.swing -= std::floor (part.swing);
    }

    const bool bendsPhase = mode == ModMode::phase || mode == ModMode::frequency;
    const bool shapesLevel = mode == ModMode::amplitude || mode == ModMode::ring;
    const auto& toBus = part.config.toBus;
    const auto numBuses = std::count (toBus.begin(), toBus.end(), true);

    StereoPiece scratch;
    StereoPiece* destination = &scratch;

    if (numBuses == 1 && ! shapesLevel)
        destination = &buffers.buses[(std::size_t) (std::find (toBus.begin(), toBus.end(), true) - toBus.begin())];
    else
        scratch.clear();

    part.oscillator.render ({ destination->left, destination->right, voiceSamples, bendsPhase ? offset : nullptr }, c.oscillatorKernel);

    if (destination != &scratch)
        return;

    if (shapesLevel)
        for (int i = 0; i < voiceSamples; ++i)
        {
            const float amount = depth.value + depth.step * (float) i;
            const float target = mode == ModMode::ring ? modulator[i] : 0.5f + 0.5f * modulator[i];
            const float gain = 1.0f + amount * (target - 1.0f);
            scratch.left[i] *= gain;
            scratch.right[i] *= gain;
        }

    for (std::size_t bus = 0; bus < buffers.buses.size(); ++bus)
        if (toBus[bus])
            for (int i = 0; i < voiceSamples; ++i)
            {
                buffers.buses[bus].left[i] += scratch.left[i];
                buffers.buses[bus].right[i] += scratch.right[i];
            }
}

void Voice::renderSources (const VoiceContext& c, VoiceBuffers& buffers, int samples)
{
    const int voiceSamples = samples * c.oversampling;

    // Modulators are read at their current phase, so this has to come before anything moves on.
    Modulators modulators;
    renderModulators (c, modulators, voiceSamples);

    for (std::size_t i = 0; i < sources.size(); ++i)
    {
        auto& s = sources[i];

        if (isNeeded (i, s.current))
            renderPart (c, i, s.current, modulators, buffers, voiceSamples);

        if (s.fadeRemaining > 0 && isNeeded (i, s.previous))
            renderPart (c, i, s.previous, modulators, buffers, voiceSamples);
    }

    for (auto& depth : modulationDepth)
        depth.advance (voiceSamples);
}
}
