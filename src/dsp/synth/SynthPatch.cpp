#include "dsp/synth/SynthPatch.h"
#include "dsp/core/Math.h"
#include <utility>

namespace daw::dsp::polysynth
{
namespace
{
constexpr double smoothingSeconds = 0.006, slotFadeSeconds = 0.005;

/** Between which values a source moves. A macro stands where it is set. */
struct Reach { float low, high; };

Reach reachOf (int s, std::span<const float> values)
{
    if (s == source::none) return { 1, 1 };
    if (s >= source::macro && s < source::macro + numMacros) { const float x = values[(std::size_t) (parameter::macros + s - source::macro)] * 0.01f; return { x, x }; }
    const bool goesBelow = (s >= source::lfo && s < source::macro) || s == source::note || s == source::random || s == source::secondRandom || s == source::alternate;
    return { goesBelow ? -1.0f : 0.0f, 1 };
}
}

float shaped (float x, float curve)
{
    const float size = std::min (1.0f, std::abs (x));
    return curve == 1.0f ? x : std::copysign (size / (size + (1.0f - size) * curve), x);
}

float curveOf (float percent)       { return std::exp2 (-0.04f * percent); }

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

    updateSlots (1.0f, 1.0f);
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
    updateSlots (slotFadeStep, smoothing);
}

void Patch::updateSlots (float fadeStep, float follow)
{
    numActive = numMoved = 0;
    usedSources.fill (false);
    isMoved.fill (false);
    movedEnvelopes.fill (false);

    for (std::size_t i = 0; i < modSlots.size(); ++i)
    {
        auto& slot = modSlots[i];
        auto& now = slot.now;
        const auto& goal = wanted[i];
        const auto isSame = [&] { return goal.source == now.source && goal.destination == now.destination && goal.via == now.via; };

        // A new connection waits until the old one has faded away.
        if (! isSame())
        {
            slot.fade -= fadeStep;

            if (slot.fade <= 0.0f || ! now.isUsed())
                slot = { goal, 0.0f };
        }

        if (isSame())
        {
            slot.fade = std::min (1.0f, slot.fade + fadeStep);
            now.amount += (goal.amount - now.amount) * follow;
            now.curve += (goal.curve - now.curve) * follow;
        }

        const float amount = now.amount * value (parameter::amounts + (int) i) * 0.01f * slot.fade;

        if (! now.isUsed() || amount == 0.0f)
            continue;

        active[numActive++] = { now.source, now.destination, now.via, amount, curveOf (now.curve) };
        usedSources[(std::size_t) now.source] = usedSources[(std::size_t) now.via] = true;

        if (! std::exchange (isMoved[(std::size_t) now.destination], true))
        {
            moved[numMoved++] = now.destination;

            if (const int e = now.destination - destination::envelopeBase; e >= 0 && e < numEnvelopes * destination::numPerEnvelope)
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

float Patch::longestRelease() const
{
    const int index = parameter::of (0, parameter::release), to = destination::of (0, destination::release);
    float normal = normalTargets[(std::size_t) index];

    for (std::size_t i = 0; i < wanted.size(); ++i)
    {
        const auto& c = wanted[i];
        if (c.destination != to || ! c.isUsed()) continue;
        const auto x = reachOf (c.source, targets), via = reachOf (c.via, targets);
        const float amount = c.amount * targets[(std::size_t) parameter::amounts + i] * 0.01f, curve = curveOf (c.curve);
        const float low = shaped (x.low, curve) * amount, high = shaped (x.high, curve) * amount;
        normal += std::max ({ low * via.low, low * via.high, high * via.low, high * via.high });
    }

    return fromNormal (table.info[(std::size_t) index], std::clamp (normal, 0.0f, 1.0f));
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

    if (whole (p::of (i, p::sync)) == 1)
        s.cyclesPerSample = beatsPerMinute / 60.0 / LfoLength::beats (whole (p::of (i, p::length))) / rate;
    else
        s.cyclesPerSample = (double) value (p::of (i, p::rate)) / rate;

    return s;
}
}
