#include "dsp/synth/SynthPatch.h"
#include "dsp/core/Math.h"
#include <utility>

namespace daw::dsp::polysynth
{
namespace
{
constexpr double smoothingSeconds = 0.006, slotFadeSeconds = 0.005;
}

float levelToGain (float db)        { return db <= silentDb ? 0.0f : dbToGain (db); }

Patch::Patch (const ParameterTable& t) : table (t)
{
    const auto size = table.info.size();
    for (auto* each : { &targets, &values, &normalTargets, &followers, &normals }) each->resize (size);
    isMoving.resize (size);
    moving.resize (size);
    destinationOf.assign (size, -1);

    for (std::size_t d = 0; d < table.destinations.size(); ++d)
        if (const int index = table.destinations[d].parameter; index >= 0)
            destinationOf[(std::size_t) index] = (int) d;
}

void Patch::prepare (double sampleRate, int samplesPerTick)
{
    rate = sampleRate;
    smoothing = (float) onePoleCoefficient (smoothingSeconds, sampleRate / samplesPerTick);
    slotFadeStep = (float) (samplesPerTick / (slotFadeSeconds * sampleRate));

    settle();
}

void Patch::set (std::size_t index, float value)
{
    targets[index] = value;

    if (table.isStepped[index])
    {
        targets[index] = values[index] = std::round (value);
        return;
    }

    normalTargets[index] = toNormal (table.info[index], value);

    if (! isMoving[index])
    {
        isMoving[index] = true;
        moving[numMoving++] = (int) index;
    }
}

void Patch::refresh (std::size_t index)
{
    if (const int d = destinationOf[index]; d >= 0)
    {
        destinationValues[(std::size_t) d] = values[index];
        destinationNormals[(std::size_t) d] = normals[index];
    }
}

void Patch::settle()
{
    numMoving = 0;
    std::fill (isMoving.begin(), isMoving.end(), (char) false);
    followers = normals = normalTargets;
    values = targets;

    for (std::size_t i = 0; i < values.size(); ++i)
        refresh (i);

    updateSlots (1.0f);
}

void Patch::tick()
{
    std::size_t kept = 0;

    for (std::size_t i = 0; i < numMoving; ++i)
    {
        const auto index = (std::size_t) moving[i];

        // Two smoothers in a row, so that the movement starts as gently as it ends.
        followers[index] += (normalTargets[index] - followers[index]) * smoothing;
        normals[index] += (followers[index] - normals[index]) * smoothing;

        if (std::abs (normalTargets[index] - normals[index]) < 1.0e-5f && std::abs (normalTargets[index] - followers[index]) < 1.0e-5f)
        {
            normals[index] = followers[index] = normalTargets[index];
            values[index] = targets[index];
            isMoving[index] = false;
        }
        else
        {
            values[index] = fromNormal (table.info[index], normals[index]);
            moving[kept++] = (int) index;
        }

        refresh (index);
    }

    numMoving = kept;
    updateSlots (slotFadeStep);
}

void Patch::updateSlots (float fadeStep)
{
    namespace p = parameter;
    numActive = numMoved = 0;
    usedSources.fill (false);
    isMoved.fill (false);
    movedEnvelopes.fill (false);

    for (int i = 0; i < numModSlots; ++i)
    {
        auto& slot = modSlots[(std::size_t) i];
        const int from = whole (p::of (i, p::source)), to = whole (p::of (i, p::destination)), via = whole (p::of (i, p::via));

        // A new connection waits until the old one has faded away.
        if (from != slot.source || to != slot.destination || via != slot.via)
        {
            slot.fade -= fadeStep;

            if (slot.fade <= 0.0f || slot.source == source::none || slot.destination == destination::none)
                slot = { from, to, via, 0.0f };
        }

        if (from == slot.source && to == slot.destination && via == slot.via)
            slot.fade = std::min (1.0f, slot.fade + fadeStep);

        const float amount = value (p::of (i, p::amount)) * 0.01f * slot.fade;

        if (slot.source == source::none || slot.destination == destination::none || amount == 0.0f)
            continue;

        active[numActive++] = { slot.source, slot.destination, slot.via, amount, std::exp2 (-0.04f * value (p::of (i, p::curve))) };
        usedSources[(std::size_t) slot.source] = usedSources[(std::size_t) slot.via] = true;

        if (! std::exchange (isMoved[(std::size_t) slot.destination], true))
        {
            moved[numMoved++] = slot.destination;

            if (const int e = slot.destination - destination::envelopeBase; e >= 0 && e < numEnvelopes * destination::numPerEnvelope)
                movedEnvelopes[(std::size_t) (e / destination::numPerEnvelope)] = true;
        }
    }
}

float Patch::modulated (int d, float share) const
{
    const auto index = (std::size_t) d;
    const int p = table.destinations[index].parameter;

    if (p < 0)
        return share * destination::pitchRange;

    return fromNormal (table.info[(std::size_t) p], std::clamp (destinationNormals[index] + share, 0.0f, 1.0f));
}

/** For times whose lowest setting means none. */
int Patch::optionalSamples (int index) const
{
    const float seconds = value (index);
    return seconds <= table.info[(std::size_t) index].min ? 0 : (int) std::lround ((double) seconds * rate);
}

EnvelopeSettings Patch::envelope (int i, const Destinations& d) const
{
    namespace p = parameter;
    const auto at = [&] (destination::Envelope which) { return d[(std::size_t) destination::of (i, which)]; };

    const auto samples = [&] (destination::Envelope which) { return (int) std::lround ((double) at (which) * rate); };

    EnvelopeSettings e;
    e.delay = optionalSamples (p::of (i, p::delay));
    e.attack = samples (destination::attack);
    e.hold = optionalSamples (p::of (i, p::hold));
    e.decay = samples (destination::decay);
    e.sustain = (double) levelToGain (at (destination::sustain));
    e.release = samples (destination::release);

    e.attackBend = EnvelopeSettings::analogueAttack + 0.065 * (double) value (p::of (i, p::attackCurve));
    e.fallBend = 5.0 + 0.05 * (double) value (p::of (i, p::decayCurve));
    e.sustainFollow = onePoleCoefficient (0.005, rate);
    return e;
}

LfoSettings Patch::lfo (int i, double beatsPerMinute) const
{
    namespace p = parameter;
    LfoSettings s;
    s.shape = choice<LfoShape> (p::of (i, p::shape));
    s.mode = choice<LfoMode> (p::of (i, p::lfoMode));
    s.startPhase = (double) value (p::of (i, p::startPhase)) / 360.0;
    s.delay = optionalSamples (p::of (i, p::lfoDelay));
    s.rise = optionalSamples (p::of (i, p::rise));
    s.smoothing = (double) value (p::of (i, p::smoothing)) * 0.001 * rate;
    s.numSteps = whole (p::of (i, p::numSteps));

    if (whole (p::of (i, p::sync)) == 1)
        s.cyclesPerSample = beatsPerMinute / 60.0 / LfoLength::beats (whole (p::of (i, p::length))) / rate;
    else
        s.cyclesPerSample = (double) value (p::of (i, p::rate)) / rate;

    for (int step = 0; step < numLfoSteps; ++step)
        s.steps[(std::size_t) step] = value (p::of (i, p::steps) + step) * 0.01f;

    return s;
}
}
