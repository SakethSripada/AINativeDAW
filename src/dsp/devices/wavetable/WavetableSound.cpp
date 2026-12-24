#include "dsp/devices/wavetable/WavetableSound.h"
#include "dsp/core/Math.h"
#include "dsp/synth/FactorySounds.h"
#include "dsp/synth/FactoryTables.h"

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

WavetableSound::WavetableSound (std::shared_ptr<const SharedSources> s) : owner (std::move (s)), shared (*owner)
{
    grains.prepare();
}

void WavetableSound::findModulators()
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

void WavetableSound::start (const VoiceContext& c, Random& random)
{
    const auto& patch = *c.patch;

    // What came later draws from a branch of its own, so that sounds made before it stay as they were.
    Random branch = random;
    Random later ((std::uint64_t) branch.bits() << 32 | branch.bits());
    grainSeed = later.bits();

    for (std::size_t i = 0; i < sources.size(); ++i)
    {
        auto& s = sources[i];
        const bool isLoop = i == noise;
        const bool isOscillator = i < (std::size_t) numOscillators;
        const float phase = isOscillator ? patch.value (p::of ((int) i, p::phase)) / 360.0f : 0.0f;
        const float randomness = isOscillator ? patch.value (p::of ((int) i, p::randomPhase)) * 0.01f : isLoop ? 1.0f : 0.0f;

        s.fadeRemaining = 0;
        s.current.config = shared.sources[i];
        s.current.userTable = isOscillator ? shared.userTables[i] : UserTable::Ref();
        s.current.swing = 0;
        s.current.oscillator.start (shared.sources[i].oscillator, phase, randomness, i == oscillator3 ? later : random);
    }
}

/** What a source should be doing at the end of the ramp, before other sources modulate it. */
UnisonOscillator::Target WavetableSound::targetOf (const VoiceContext& c, std::size_t index, const Target& to)
{
    const auto& patch = *c.patch;
    const auto& destinations = to.destinations;
    const double pitch = to.pitch;
    auto& levelGain = gains[index];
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
        const int loopLength = 1 << shared.sources[noise].oscillator.table->level (0).lengthLog2;
        t.hz = FactoryTables::noiseRate / loopLength * std::exp2 (tracking * (pitch - 60.0) / 12.0);
        t.gainLeft = t.gainRight = levelGain (destinations[d::noiseLevel]);
        t.spread.stereo = 1;
        return t;
    }

    const int i = (int) index;
    const auto at = [&] (d::Oscillator which) { return destinations[(std::size_t) d::of (i, which)]; };
    const float gain = levelGain (at (d::level)), side = at (d::pan) * 0.01f;
    const float angle = (side + 1.0f) * (float) (pi / 4);

    t.hz = pitchToHz (pitch + (double) destinations[(std::size_t) d::pitchOf (i)] + 12.0 * patch.whole (p::of (i, p::octave))
                       + patch.whole (p::of (i, p::semitones)) + 0.01 * (double) at (d::fine));
    t.gainLeft = side == 0.0f ? gain : gain * std::cos (angle) * std::numbers::sqrt2_v<float>;
    t.gainRight = side == 0.0f ? gain : gain * std::sin (angle) * std::numbers::sqrt2_v<float>;
    t.position = at (d::position) * 0.01f;
    t.warp = at (d::warp) * 0.01f;
    t.spread = { at (d::detune), patch.value (p::of (i, p::detuneCurve)), at (d::blend) * 0.01f, at (d::spread) * 0.01f,
                 patch.value (p::of (i, p::positionSpread)) * 0.01f, patch.value (p::of (i, p::warpSpread)) * 0.01f };
    return t;
}

/** The same for the two that play recorded sounds. */
void WavetableSound::setSoundTargets (const VoiceContext& c, const Target& to)
{
    const auto& patch = *c.patch;
    const int samples = to.samples * c.oversampling, fade = std::max (samplesPerTick, (int) (changeFadeSeconds * c.sampleRate)) * c.oversampling;
    const auto at = [&] (int which) { return to.destinations[(std::size_t) which]; };

    const auto targetFor = [&] (SoundIndex index, int root, int pitchTarget, float fine, float level, float side)
    {
        // Built-in sounds have a root of their own. The five settings follow each other in both.
        const double key = shared.userSounds[index] ? (double) patch.whole (root) : (double) FactorySounds::root;
        const double tracking = (double) patch.value (root + 1) * 0.01;
        const double semitones = tracking * (to.pitch - key) + (double) at (pitchTarget) + 12.0 * patch.whole (root + 2) + patch.whole (root + 3) + 0.01 * (double) fine;
        const auto* buffer = shared.sounds[index].buffer;
        const float gain = soundGains[index] (level), pan = side * 0.01f;
        return SoundTarget { (buffer != nullptr ? buffer->sampleRate() : c.sampleRate) / c.voiceRate() * std::exp2 (semitones / 12.0),
                             gain * std::min (1.0f, 1.0f - pan), gain * std::min (1.0f, 1.0f + pan) };
    };

    if (const auto& config = shared.sounds[sampleSound]; config.isOn || sample.isHeard())
    {
        if (to.isFirst) sample.start (config, shared.userSounds[sampleSound], at (d::sampleStart) * 0.01f);
        else            sample.configure (config, shared.userSounds[sampleSound], fade);
        sample.setTarget (targetFor (sampleSound, p::sampleRoot, d::samplePitch, at (d::sampleFine), at (d::sampleLevel), at (d::samplePan)), samples, to.isFirst, to.hasArrived);
    }

    if (const auto& config = shared.sounds[grainSound]; config.isOn || grains.isHeard())
    {
        if (to.isFirst) grains.start (config, shared.userSounds[grainSound], grainSeed, c.voiceRate());
        else            grains.configure (config, shared.userSounds[grainSound], fade);
        grains.setTarget ({ targetFor (grainSound, p::grainRoot, d::grainPitch, at (d::grainFine), at (d::grainLevel), at (d::grainPan)),
                            at (d::grainPosition) * 0.01f, at (d::grainScan) * 0.01f, at (d::grainDensity), at (d::grainSize) * 0.001f, at (d::grainScatter) * 0.001f,
                            at (d::grainPitchSpread), patch.value (p::grainReverse) * 0.01f, patch.value (p::grainWidth) * 0.01f, patch.value (p::grainShape) * 0.01f },
                          samples, to.isFirst, to.hasArrived);
    }
}

void WavetableSound::setTarget (const VoiceContext& c, const Target& to)
{
    setSoundTargets (c, to);
    const int voiceSamples = to.samples * c.oversampling;
    const int fadeLengthInSamples = std::max (samplesPerTick, (int) (changeFadeSeconds * c.sampleRate));

    for (std::size_t i = 0; i < sources.size(); ++i)
    {
        auto& s = sources[i];

        if (s.fadeRemaining == 0 && s.current.config != shared.sources[i])
        {
            s.previous = s.current;
            s.current.config = shared.sources[i];

            if (i < shared.userTables.size())
                s.current.userTable = shared.userTables[i];

            s.current.oscillator.startFrom (s.previous.oscillator, shared.sources[i].oscillator, to.random);
            s.fadeRemaining = fadeLengthInSamples;
        }
    }

    findModulators();
    std::array<UnisonOscillator::Target, numSources> targets;

    for (std::size_t i = 0; i < sources.size(); ++i)
        if (isNeeded (i, sources[i].current) || (sources[i].fadeRemaining > 0 && isNeeded (i, sources[i].previous)))
            targets[i] = targetOf (c, i, to);

    for (std::size_t i = 0; i < sources.size(); ++i)
    {
        auto& s = sources[i];
        const float faded = (float) std::max (0, s.fadeRemaining - to.samples) / (float) fadeLengthInSamples;

        if (i < (std::size_t) numOscillators)
        {
            const float depth = depthFor (s.current.config.modMode, to.destinations[(std::size_t) d::of ((int) i, d::modAmount)] * 0.01f);

            if (to.isFirst)
                modulationDepth[i].jump (depth);
            else
                modulationDepth[i].aim (depth, voiceSamples, to.hasArrived);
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
                part.oscillator.setTarget (target, c.voiceRate(), c.harmonicLimitHz, voiceSamples, to.hasArrived);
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

void WavetableSound::renderModulators (const VoiceContext& c, Modulators& output, int voiceSamples) const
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
            s.current.oscillator.renderCenter (out, 1.0f, 0.0f, shared.kernel);
            continue;
        }

        const float faded = (float) s.fadeRemaining / fadeLengthInSamples;
        const float step = 1.0f / (fadeLengthInSamples * (float) c.oversampling);
        s.current.oscillator.renderCenter (out, 1.0f - faded, step, shared.kernel);
        s.previous.oscillator.renderCenter (out, faded, -step, shared.kernel);
    }
}

void WavetableSound::renderPart (std::size_t index, Part& part, const Modulators& modulators, VoiceBuffers& buffers, int voiceSamples)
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
        // The pitch moves within the piece, and how far must not depend on where pieces begin.
        const float speed = (float) part.oscillator.increment() * 0x1p-32f, speedStep = (float) part.oscillator.incrementStep() * 0x1p-32f;
        float swing = 0;

        for (int i = 0; i < voiceSamples; ++i)
        {
            offset[i] = (float) part.swing + swing;
            swing += modulator[i] * (speed + speedStep * (float) i) * (depth.value + depth.step * (float) i);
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

    part.oscillator.render ({ destination->left, destination->right, voiceSamples, bendsPhase ? offset : nullptr }, shared.kernel);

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

void WavetableSound::render (const VoiceContext& c, VoiceBuffers& buffers, int samples)
{
    const int voiceSamples = samples * c.oversampling;

    // Modulators are read at their current phase, so this has to come before anything moves on.
    Modulators modulators;
    renderModulators (c, modulators, voiceSamples);

    for (std::size_t i = 0; i < sources.size(); ++i)
    {
        auto& s = sources[i];

        if (isNeeded (i, s.current))
            renderPart (i, s.current, modulators, buffers, voiceSamples);

        if (s.fadeRemaining > 0 && isNeeded (i, s.previous))
            renderPart (i, s.previous, modulators, buffers, voiceSamples);
    }

    for (auto& depth : modulationDepth)
        depth.advance (voiceSamples);

    if (sample.isHeard()) sample.render (buffers, voiceSamples);
    if (grains.isHeard()) grains.render (buffers, voiceSamples);
}

void WavetableSound::finishPiece (int samples)
{
    for (auto& s : sources)
        if (s.fadeRemaining > 0 && (s.fadeRemaining = std::max (0, s.fadeRemaining - samples)) == 0)
            s.previous.userTable.reset();
}

void WavetableSound::stop()
{
    sample.stop();
    grains.stop();

    for (auto& s : sources)
    {
        s.current.userTable.reset();
        s.previous.userTable.reset();
    }
}
}
