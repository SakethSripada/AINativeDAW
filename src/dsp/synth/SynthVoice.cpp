#include "dsp/synth/SynthVoice.h"
#include "dsp/core/Math.h"

namespace daw::dsp::polysynth
{
namespace
{
namespace d = destination;
namespace p = parameter;
}

void Voice::start (const Note& note, double startPitch, std::uint64_t randomSeed)
{
    state = State::held;
    noteNumber = note.id;
    velocity = note.velocity;
    releaseVelocity = 0;
    isOdd = note.isOdd;
    pan = note.pan;
    expression = heard = { note.bend };
    seed = randomSeed;
    random = Random (randomSeed);
    isNew = needsTick = true;
    mustRetrigger = mustRelease = mustMove = isResting = false;
    leftOver = 1;
    quietFor = 0;
    ringOut.reset();
    planned = remaining = 0;
    targetPitchInSemitones = startPitch;
    glide.jumpTo (startPitch);
    fade.reset();
}

void Voice::release (float letGo)
{
    if (state != State::held)
        return;

    state = State::released;
    releaseVelocity = letGo;
    mustRelease = needsTick = true;
}

void Voice::kill()
{
    state = State::idle;
    fade.reset();

    if (sound != nullptr)
        sound->stop();
}

void Voice::moveTo (double pitch, std::int64_t samples, double curve)
{
    targetPitchInSemitones = pitch;
    moveSamples = samples;
    moveCurve = curve;
    mustMove = needsTick = true;
}

float Voice::level() const
{
    return isNew ? 1.0f : (envelopes[0].isRising() ? 1.0f : (float) envelopes[0].level()) * sound->level();
}

float LevelGain::operator() (float newDb)
{
    if (newDb != db)
    {
        db = newDb;
        gain = levelToGain (newDb);
    }

    return gain;
}

LfoSettings Voice::lfoSettings (const VoiceContext& c, std::size_t i) const
{
    LfoSettings settings = c.lfos[i];

    // A free LFO is the same for every note, so what moves with the note can't change its speed.
    if (settings.mode == LfoMode::free)
        return settings;

    const float rate = destinations[(std::size_t) d::lfoRate + i];

    if (c.patch->whole (p::of ((int) i, p::sync)) == 0)
        settings.cyclesPerSample = (double) rate / c.sampleRate;
    else if (const float still = c.patch->value (p::of ((int) i, p::rate)); rate != still)
        settings.cyclesPerSample *= (double) (rate / still);

    return settings;
}

void Voice::evaluate (const VoiceContext& c)
{
    const auto& patch = *c.patch;
    destinations = patch.destinations();

    std::array<float, (std::size_t) d::limit> sums;

    for (const int to : patch.movedDestinations())
        sums[(std::size_t) to] = 0;

    for (const auto& slot : patch.slots())
    {
        float x = shaped (sourceValues[(std::size_t) slot.source], slot.curve) * slot.amount;

        if (slot.via != source::none)
            x *= sourceValues[(std::size_t) slot.via];

        sums[(std::size_t) slot.destination] += x;
    }

    for (const int to : patch.movedDestinations())
        destinations[(std::size_t) to] = patch.modulated (to, sums[(std::size_t) to]);

    for (std::size_t i = 0; i < envelopes.size(); ++i)
    {
        const bool isMoved = patch.isEnvelopeMoved ((int) i);

        if (isMoved)
            ownEnvelopeSettings[i] = patch.envelope ((int) i, destinations);

        envelopeSettings[i] = isMoved ? &ownEnvelopeSettings[i] : &c.envelopes[i];
    }
}

/** Brings everything to the present after a ramp, or part of one, has been played. */
void Voice::catchUp (const VoiceContext& c)
{
    const int elapsed = planned - remaining;
    const bool hasArrived = remaining == 0;
    glide.advance (elapsed);

    for (std::size_t i = 1; i < envelopes.size(); ++i)
    {
        if (hasArrived)
            envelopes[i] = nextEnvelopes[i];
        else
            envelopes[i].advance (elapsed, *envelopeSettings[i]);
    }

    for (std::size_t i = 0; i < lfos.size(); ++i)
    {
        if (isLfoAsleep[i])
        {
            lfoSleep[i] += elapsed;
            continue;
        }

        if (hasArrived)
            lfos[i] = nextLfos[i];
        else
            lfos[i].advance (elapsed, lfoSettings (c, i));

        if (c.lfos[i].mode == LfoMode::free)
            lfos[i].setCycles (c.freeCycles[i]);
    }
}

void Voice::begin (const VoiceContext& c)
{
    const auto& patch = *c.patch;
    sourceValues.fill (0.0f);
    sourceValues[source::velocity] = velocity;
    sourceValues[source::random] = random.bipolar();
    sourceValues[source::secondRandom] = Random::hash (seed, 1000);     // apart from the generator, which others follow
    sourceValues[source::alternate] = isOdd ? 1.0f : -1.0f;
    destinations = patch.destinations();

    for (std::size_t i = 0; i < lfos.size(); ++i)
    {
        lfos[i].start (seed + i);
        lfos[i].setCycles (c.lfos[i].mode == LfoMode::free ? c.freeCycles[i] : 0.0);
        lfos[i].settle (c.lfos[i]);
        sourceValues[source::lfo + i] = lfos[i].value (c.lfos[i]);
        isLfoAsleep[i] = false;
        lfoSleep[i] = 0;
    }

    for (std::size_t i = 0; i < (std::size_t) numMacros; ++i)
        sourceValues[source::macro + i] = patch.value (p::macros + (int) i) * 0.01f;

    followExpression (c);
    evaluate (c);

    for (std::size_t i = 0; i < envelopes.size(); ++i)
    {
        envelopes[i].reset();
        envelopes[i].start (*envelopeSettings[i]);
    }

    sound->start (c, random);
    dcBlocker.prepare (c.voiceRate());

    for (std::size_t slot = 0; slot < filters.size(); ++slot)
        for (std::size_t choice = 0; choice < 2; ++choice)
            if (c.filters[slot].choices[choice].isOn)
                startFilter (slot, choice, c.filters[slot].choices[choice].type);
}

void Voice::startFilter (std::size_t slot, std::size_t choice, FilterType type)
{
    const auto memory = (slot * 2 + choice) * 2;
    filters[slot][choice].start (type, combMemory[memory], combMemory[memory + 1]);
}

void Voice::tick (const VoiceContext& c, int samplesToSharedTick)
{
    const bool wasNew = isNew;
    const bool hasArrived = remaining == 0;

    if (isNew)
        begin (c);
    else
        catchUp (c);

    if (mustRetrigger)
    {
        for (std::size_t i = 0; i < envelopes.size(); ++i)
            envelopes[i].start (*envelopeSettings[i]);

        for (std::size_t i = 0; i < lfos.size(); ++i)
            if (c.lfos[i].mode != LfoMode::free)
            {
                lfos[i].start (random.bits());
                lfoSleep[i] = 0;
            }

        sound->retrigger();
    }

    if (mustRelease)
    {
        for (std::size_t i = 0; i < envelopes.size(); ++i)
            envelopes[i].release (*envelopeSettings[i]);

        sound->release();
    }

    if (mustMove)
        glide.glideTo (targetPitchInSemitones, moveSamples, moveCurve);

    isNew = mustRetrigger = mustRelease = mustMove = needsTick = false;

    planned = samplesToSharedTick;
    if (glide.samplesLeft() > 0)
        planned = (int) std::min<std::int64_t> (planned, glide.samplesLeft());
    remaining = planned;

    // Read every source where it will be when the ramp ends.
    const auto& patch = *c.patch;

    for (std::size_t i = 0; i < envelopes.size(); ++i)
    {
        if (i == 0 && ! patch.isSourceUsed (source::envelope))
            continue;

        nextEnvelopes[i] = envelopes[i];
        nextEnvelopes[i].advance (planned, *envelopeSettings[i]);
        sourceValues[source::envelope + i] = (float) nextEnvelopes[i].level();
    }

    for (std::size_t i = 0; i < lfos.size(); ++i)
    {
        if (! patch.isSourceUsed (source::lfo + (int) i))
        {
            isLfoAsleep[i] = true;
            continue;
        }

        const auto settings = lfoSettings (c, i);

        if (isLfoAsleep[i])
        {
            lfos[i].skip (lfoSleep[i], settings);
            if (settings.mode == LfoMode::free)
                lfos[i].setCycles (c.freeCycles[i]);

            lfos[i].settle (settings);
            isLfoAsleep[i] = false;
            lfoSleep[i] = 0;
        }

        nextLfos[i] = lfos[i];
        nextLfos[i].advance (planned, settings);
        sourceValues[source::lfo + i] = nextLfos[i].value (settings);
    }

    for (std::size_t i = 0; i < (std::size_t) numMacros; ++i)
        sourceValues[source::macro + i] = patch.value (p::macros + (int) i) * 0.01f;

    sourceValues[source::note] = std::clamp ((float) (glide.valueAfter (planned) - 60.0) / 60.0f, -1.0f, 1.0f);
    followExpression (c);

    evaluate (c);

    const float softness = patch.value (p::velocityAmount) * 0.01f;
    const float loudness = (1.0f - softness + softness * velocity * velocity) * volumeGain (destinations[d::volume]);
    const float angle = (pan + 1.0f) * (float) (pi / 4);
    const float left = loudness * (pan == 0.0f ? 1.0f : std::cos (angle) * std::numbers::sqrt2_v<float>);
    const float right = loudness * (pan == 0.0f ? 1.0f : std::sin (angle) * std::numbers::sqrt2_v<float>);

    if (wasNew)
    {
        gainLeft.jump (left);
        gainRight.jump (right);
    }
    else
    {
        gainLeft.aim (left, planned, hasArrived);
        gainRight.aim (right, planned, hasArrived);
    }

    const double pitch = glide.valueAfter (planned) + (double) (c.bendSemitones + heard.bend + destinations[d::pitch]);
    sound->setTarget (c, { destinations, pitch, planned, wasNew, hasArrived, random, velocity });

    // When the sound ends by itself, the filters and the DC blocker still give out what they hold.
    constexpr float inaudible = 2.0e-5f;
    constexpr double longestEcho = 0.05;
    quietFor = leftOver < inaudible ? quietFor + planned : 0;
    isResting = envelopes[0].hasEnded (*envelopeSettings[0]) || (sound->isSilent() && quietFor > longestEcho * c.sampleRate);
    if (state == State::released && sound->hasEnded()) ringOut.start ((int) (longestRing * c.sampleRate));
    leftOver = 0;
    updateFilters (c, hasArrived);
}

/** Moves the note's own bend, pressure and timbre to where they are at the end of the ramp. */
void Voice::followExpression (const VoiceContext& c)
{
    constexpr double seconds = 0.004;
    const float share = planned > 0 ? (float) onePoleCoefficient (seconds, c.sampleRate / planned) : 1.0f;

    const auto approach = [=] (float& value, float goal)
    {
        const float distance = goal - value;
        value = std::abs (distance) < 1.0e-4f ? goal : value + distance * share;
    };

    approach (heard.bend, expression.bend);
    approach (heard.pressure, std::max (expression.pressure, c.channelPressure));
    approach (heard.timbre, expression.timbre);
    sourceValues[source::pressure] = heard.pressure;
    sourceValues[source::timbre] = heard.timbre;
    sourceValues[source::wheel] = c.wheel;
    sourceValues[source::releaseVelocity] = releaseVelocity;
}

void Voice::updateFilters (const VoiceContext& c, bool hasArrived)
{
    const auto& patch = *c.patch;
    const double octaves = (glide.valueAfter (planned) + (double) (c.bendSemitones + heard.bend) - 60.0) / 12.0;

    for (std::size_t slot = 0; slot < filters.size(); ++slot)
    {
        const auto& chosen = c.filters[slot];
        const int i = (int) slot;
        const auto at = [&] (d::Filter which) { return destinations[(std::size_t) d::of (i, which)]; };
        const float tracking = patch.value (p::of (i, p::keyTracking)) * 0.01f;

        FilterSettings settings;
        settings.cutoffHz = at (d::cutoff) * (tracking == 0.0f ? 1.0f : (float) std::exp2 (octaves * (double) tracking));
        settings.resonance = at (d::resonance) * 0.01f;
        settings.driveDb = at (d::drive);
        settings.morph = at (d::morph) * 0.01f;
        settings.mix = at (d::mix) * 0.01f;

        for (std::size_t choice = 0; choice < 2; ++choice)
            if (chosen.choices[choice].isOn && (choice == chosen.current || chosen.fadeRemaining > 0))
                filters[slot][choice].setTarget (settings, c.voiceRate(), planned * c.oversampling, hasArrived);
    }
}

void Voice::finishPiece (int samples)
{
    if (isResting)
        envelopes[0].advance (samples, *envelopeSettings[0]);

    remaining -= samples;
    fade.advance (samples);
    ringOut.advance (samples);

    sound->finishPiece (samples);

    if (fade.isFinished() || ringOut.isFinished() || ! envelopes[0].isActive() || (ringOut.isActive() && isResting))
        kill();
}

void Voice::mix (const VoiceContext& c, StereoPiece& input, StereoPiece& output, int samples)
{
    dcBlocker.process (input.left, input.right, samples * c.oversampling);

    for (int i = 0; i < samples * c.oversampling; ++i)
        leftOver = std::max ({ leftOver, std::abs (input.left[i]), std::abs (input.right[i]) });

    float envelope[samplesPerTick + 1];
    envelopes[0].render (envelope, samples, *envelopeSettings[0]);
    envelope[samples] = (float) envelopes[0].level();

    for (const auto* f : { &fade, &ringOut })
        if (f->isActive())
            for (int i = 0; i <= samples; ++i)
                envelope[i] *= f->gainAfter (i);

    const int factor = c.oversampling;
    float gains[pieceRoom];

    if (factor == 1)
        std::copy_n (envelope, samples, gains);
    else
        for (int i = 0; i < samples; ++i)
        {
            gains[2 * i] = envelope[i];
            gains[2 * i + 1] = 0.5f * (envelope[i] + envelope[i + 1]);
        }

    const float perSample = 1.0f / (float) factor;

    for (int i = 0; i < samples * factor; ++i)
    {
        const float position = (float) i * perSample;
        output.left[i] += input.left[i] * gains[i] * (gainLeft.value + gainLeft.step * position);
        output.right[i] += input.right[i] * gains[i] * (gainRight.value + gainRight.step * position);
    }

    gainLeft.advance (samples);
    gainRight.advance (samples);
}
}
