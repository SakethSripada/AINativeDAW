#include "dsp/devices/epiano/EpianoVoice.h"

namespace daw::dsp::epiano
{
namespace
{
/** What tells the two instruments apart. Modes are those of a bar fixed at one end, 6.27 and 17.5 times
    the first for an even one. A weight near the free end, the tuning spring of a tine or the solder of a
    reed, lowers the first more than the others and so moves them apart. */
struct Build
{
    double second, third;                       // times the first
    float secondLevel, thirdLevel;
    double secondSeconds, thirdSeconds;         // to fade by 60 dB, at middle C
    double seconds, secondsPerOctave;           // of the first at middle C, and how much shorter an octave above
    double contact;                             // seconds at middle C, for a medium hammer
    float swing;                                // of a hard note at middle C, beside the reach of the pickup
};

constexpr Build builds[]
{
    { 7.11, 20.2, 0.55f, 0.40f, 0.55, 0.16, 11.0, 0.62, 0.0016, 0.95f },
    { 7.9, 22.0, 0.25f, 0.15f, 0.20, 0.07, 5.2, 0.66, 0.0018, 1.75f }
};

constexpr double beatHz = 0.21;                 // between a tine and its tone bar
constexpr double mostCycles = 1.15;             // of the note while the hammer touches; a longer push would only bend the bar

const Build& buildOf (Model m)                  { return builds[(std::size_t) m]; }
double octavesFrom (double key)                 { return (key - 60.0) / 12.0; }
}

float EpianoVoice::fluxAt (float x) const
{
    // Past a pointed pole, the field is a hill: strongest right before it and falling off to both sides.
    if (model == Model::tine)
    {
        const float u = x * reach.value + offset.value;
        return 1.0f / (1.0f + u * u);
    }

    // A reed swings into the gap of its frame, and the closer it gets the faster the charge grows.
    const float u = x * reach.value + offset.value - 0.35f;
    return 0.62f / (1.0f - 0.72f * u / std::sqrt (1.0f + u * u));
}

void EpianoVoice::aim (Moving& m, float target, int samples, bool isFirst)
{
    if (isFirst) m.value = target;
    m.target = target;
    m.step = (target - m.value) / (float) samples;
}

void EpianoVoice::strike (const Context& c, bool isRinging)
{
    const auto own = [this] (std::uint64_t which) { return Random::hash ((std::uint64_t) std::llround (key() * 100.0), which); };

    if (! isRinging)
    {
        modes.clear();
        hammer.stop();
        lastFlux = blocked = 0;
        thud.stop();
        isFirst = true;
        model = c.model;
        ownTune = own (1);
        ownTone = own (2);
        ownLevel = own (3);
    }

    const auto& b = buildOf (model);
    const double octaves = octavesFrom (key());

    // A curve through 0 and 1: firmer hands are needed below 0.
    const float speed = std::pow (std::max (0.01f, press.velocity), std::exp2 (-c.touch)) , force = std::pow (speed, 1.35f);
    strength = (1.0f - c.dynamics) + c.dynamics * force;
    strength *= dbToGain (3.0f * c.wear * ownLevel);

    // Felt and rubber give way less at speed, so a hard blow is also a short one.
    const double softness = std::exp2 (2.4 * (0.5 - (double) c.hardness) - 0.5 * (double) c.wear * (double) ownTone);
    const double hz = pitchToHz (key()), size = std::exp2 (octaves > 0.0 ? -0.8 * octaves : -0.3 * octaves);
    const double contact = std::min (mostCycles / hz, b.contact * softness * size * std::pow (std::max (0.08, (double) speed), -0.3));
    hammer.start (contact, 1.0, c.voiceRate);

    // High tines are short and stiff and hardly move.
    const double swing = (double) (b.swing * strength) * std::exp2 (-0.42 * std::max (-0.9, octaves));
    const double first = swing / std::max (0.05, struck::ContactPulse::reach (hz, contact));
    const double high = (double) c.bell * (double) c.bell * 4.0 * std::exp2 (0.5 * (double) (c.wear * ownTone));
    pushes = { first * 0.8, first * 0.2, first * (double) b.secondLevel * high, first * (double) b.thirdLevel * high };
    weights.fill (1.0f);

    knock.start (420.0 * std::exp2 (0.35 * octaves) * (0.6 + (double) c.hardness), 0.035, 0.35f * c.keyNoise * c.keyNoise * strength, c.voiceRate, press.seed);
    damping = 0;
    loudness = strength;
}

void EpianoVoice::letGo (const Context& c, float velocity)
{
    // A key that is let go slowly lowers its felt slowly.
    releaseScale = std::exp2 (1.2 * (0.5 - (double) velocity));
    thud.start (260.0, 0.05, 0.30f * c.damperNoise * c.damperNoise * (0.4f + velocity) * (0.3f + 0.7f * std::sqrt (strength)), c.voiceRate, press.seed + 1);
}

void EpianoVoice::tick (const Context& c)
{
    const auto& b = buildOf (model);
    const double octaves = octavesFrom (key()), wear = (double) c.wear;
    const double stretched = (double) c.stretch * 0.02 * octaves * std::abs (octaves);
    const double hz = pitchToHz (pitch + (double) c.shift + stretched + 0.07 * wear * (double) ownTune);

    // The felt touches down over a few milliseconds and stops the high modes at once.
    if (! isHeld) damping = std::min (1.0, damping + struck::samplesPerTick * 2 / (0.012 * releaseScale * c.voiceRate));

    const double ring = b.seconds * std::exp2 (-b.secondsPerOctave * octaves) * (double) c.decay;
    const double stop = (double) c.damperSeconds * releaseScale * std::exp2 (-0.35 * octaves);
    const auto seconds = [&] (double free, double damped) { return 1.0 / ((1.0 - damping) / free + damping / std::min (free, damped)); };
    const double highs = std::exp2 (-0.45 * octaves) * std::sqrt ((double) c.decay);

    modes.set (0, hz, seconds (ring, stop), pushes[0], c.voiceRate);
    modes.set (1, hz + (model == Model::tine ? beatHz : -beatHz), seconds (ring * 1.7, stop), pushes[1], c.voiceRate);
    modes.set (2, hz * b.second, seconds (b.secondSeconds * highs, stop * 0.25), pushes[2], c.voiceRate);
    modes.set (3, hz * b.third, seconds (b.thirdSeconds * highs, stop * 0.15), pushes[3], c.voiceRate);

    // Near the pole the field is narrow, so the same swing goes through more of it.
    const double narrow = std::exp2 (1.1 - 2.2 * (double) c.distance + 0.3 * wear * (double) ownTone);
    const double loud = model == Model::tine ? 1.05 / (narrow * twoPi * hz) * c.voiceRate : 1.0 / narrow;
    const int samples = struck::samplesPerTick * (c.voiceRate >= 80000 ? 2 : 1);
    aim (reach, (float) narrow, samples, isFirst);
    aim (offset, c.position * 1.25f + 0.12f * c.wear * ownTone, samples, isFirst);
    aim (scale, (float) (loud * std::sqrt (narrow)), samples, isFirst);

    const float place = std::clamp ((float) octaves / 2.5f, -1.0f, 1.0f) * c.width, side = std::clamp (press.pan + place, -1.0f, 1.0f), angle = (side + 1.0f) * (float) (pi / 4);
    aim (left, side == 0.0f ? 1.0f : std::cos (angle) * std::numbers::sqrt2_v<float>, samples, isFirst);
    aim (right, side == 0.0f ? 1.0f : std::sin (angle) * std::numbers::sqrt2_v<float>, samples, isFirst);
    highPass = 1.0 - std::exp (-twoPi * 35.0 / c.voiceRate);
    if (isFirst) lastFlux = fluxAt (modes.sum (weights));
    if (isFirst) blocked = lastFlux;
    isFirst = false;

    loudness = std::min (1.0f, modes.swing (0) + modes.swing (1) + 0.1f * modes.swing (2)) + (hammer.isActive() ? strength : 0.0f);
    if (loudness < 1.0e-5f && ! hammer.isActive() && ! thud.isActive() && ! knock.isActive()) finish();
}

void EpianoVoice::render (const Context&, struck::Piece& out, int samples)
{
    const float share = (float) highPass;

    for (int i = 0; i < samples; ++i)
    {
        modes.step (hammer.next());
        const float flux = fluxAt (modes.sum (weights));

        // A coil hears how fast the field changes. The reed's charge is heard as it is, without what doesn't move.
        float y = 0;
        if (model == Model::tine) y = (lastFlux - flux) * scale.value;
        else
        {
            blocked += (flux - blocked) * share;
            y = (flux - blocked) * scale.value;
        }
        lastFlux = flux;

        y += knock.next() + thud.next();
        if (isFading()) y *= fade.next();
        out.left[(std::size_t) i] += y * left.value;
        out.right[(std::size_t) i] += y * right.value;
        for (auto* m : { &offset, &reach, &scale, &left, &right }) m->value += m->step;
    }

    if (fade.isFinished()) kill();
}
}
