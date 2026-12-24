#include "dsp/devices/mallet/MalletVoice.h"

namespace daw::dsp::mallet
{
namespace
{
constexpr double mostHz = 19000;

double octavesFrom (double key)                 { return (key - 60.0) / 12.0; }
}

void MalletVoice::aim (Moving& m, float target, int samples, bool isFirst)
{
    if (isFirst) m.value = target;
    m.step = (target - m.value) / (float) samples;
}

void MalletVoice::add (const Partial& p)
{
    if (numPartials < maxModes) partials[(std::size_t) numPartials++] = p;
}

void MalletVoice::layOutList (const Build& b, const Context& c, double push)
{
    const double octaves = octavesFrom (key()), root = pitchToHz (key());
    const double fixed = std::exp2 (-b.shorter * octaves) * (double) c.decay;

    // Even a tuned bar moves its overtones apart when it is made stiffer.
    const double apart = 0.25 * ((double) c.stiffness - 0.5);

    for (std::size_t m = 0; m < b.modes.size() && b.modes[m].level > 0.0f; ++m)
    {
        const auto& mode = b.modes[m];
        const double ratio = mode.ratio <= 1.0 ? mode.ratio : std::pow (mode.ratio, 1.0 + apart);
        if (root * ratio > mostHz) continue;

        const double share = (double) mode.level * shapeAt (b.shape, (int) m, (double) c.position) * push;
        const auto seconds = (float) ((double) mode.seconds * fixed * std::pow (std::max (1.0, ratio), 1.4 * ((double) c.tone - 0.5)));

        if (b.split > 0.0)
        {
            const double off = b.split * (0.3 + 0.2 * (double) m) * (double) (1.0f + 0.3f * Random::hash ((std::uint64_t) std::llround (key() * 100), m));
            add ({ ratio, 0, (float) (share * 0.64), seconds });
            add ({ ratio, off, (float) (share * 0.42), seconds * 0.85f });
        }
        else
        {
            add ({ ratio, 0, (float) share, seconds });
        }
    }
}

void MalletVoice::layOutString (const Build& b, const Context& c, double push)
{
    const double octaves = octavesFrom (key()), root = pitchToHz (key());
    const double stiff = b.inharmonicity * std::exp2 (1.1 * octaves) * std::exp2 (9.0 * ((double) c.stiffness - 0.5));
    const double lowest = 6.9078 / (b.seconds * std::exp2 (-b.shorter * octaves));
    const double bright = std::exp2 (-3.0 * ((double) c.tone - 0.5));
    const double inTune = std::sqrt (1.0 + stiff);

    for (int n = 1; numPartials < maxModes; ++n)
    {
        const double ratio = n * std::sqrt (1.0 + stiff * n * n) / inTune, hz = root * ratio;
        if (hz > mostHz) break;

        // The bridge feels the slope at the end of the string, which falls more slowly than its movement.
        const double share = shapeAt (Shape::string, n - 1, (double) c.position) / std::pow (n, b.lean) * push * 1.6;
        const double loss = (lowest + b.highLoss * bright * std::pow (hz / 1000.0, 1.5)) / (double) c.decay;
        const auto seconds = (float) (6.9078 / loss);

        if (n <= twins)
        {
            // Across the soundboard the string is held loosely and loses less, so a quiet part of the note lasts longer.
            add ({ ratio, 0, (float) (share * 0.8), seconds });
            add ({ ratio, b.split * std::sqrt (n), (float) (share * 0.28), seconds * 2.0f });
        }
        else
        {
            add ({ ratio, 0, (float) share, seconds });
        }
    }
}

void MalletVoice::strike (const Context& c, bool isStillRinging)
{
    if (! isStillRinging)
    {
        modes.clear();
        isFirst = true;
        model = c.model;
    }

    const auto& b = buildOf (model);
    const double octaves = octavesFrom (key());
    const float speed = std::pow (std::max (0.01f, press.velocity), std::exp2 (-c.touch));
    strength = (1.0f - c.dynamics) + c.dynamics * std::pow (speed, 1.4f);

    const double hz = pitchToHz (key());
    const double contact = std::min (1.0 / hz, b.contact * std::exp2 (-b.contactPerOctave * octaves) * std::exp2 (3.6 * (0.5 - (double) c.hardness))
                                                   * std::pow (std::max (0.08, (double) speed), -0.35));

    // What the lowest mode loses to a long touch is made up for, so that a soft mallet isn't a quiet one.
    const double push = (double) (b.gain * strength) / std::max (0.08, struck::ContactPulse::reach (hz, contact));

    numPartials = 0;
    if (b.shape == Shape::string) layOutString (b, c, push);
    else                          layOutList (b, c, push);
    numSounding = numPartials;
    modes.use (numPartials);
    mallet.start (contact, 1.0, c.voiceRate);

    knock.start (b.noiseHz * std::exp2 (0.25 * octaves) * std::exp2 (1.6 * ((double) c.hardness - 0.5)), b.noiseSeconds, 2.2f * b.noiseLevel * c.noise * strength, c.voiceRate, press.seed);
    damping = 0;
    loudness = strength;
}

void MalletVoice::tick (const Context& c)
{
    if (! isHeld && ! c.isRinging) damping = std::min (1.0, damping + c.samplesPerTick / (0.008 * c.voiceRate));

    const double hz = pitchToHz (pitch + (double) c.shift), stop = (double) c.releaseSeconds;
    float loudest = 0;
    int last = 0;

    for (int m = 0; m < numSounding; ++m)
    {
        const auto& p = partials[(std::size_t) m];
        const double free = (double) p.seconds, damped = std::min (free, stop * std::max (0.15, 1.0 / std::sqrt (std::max (1.0, p.ratio))));
        modes.set (m, hz * p.ratio + p.offsetHz, 1.0 / ((1.0 - damping) / free + damping / damped), (double) p.push, c.voiceRate);

        const float swing = modes.swing (m);
        loudest = std::max (loudest, swing);
        if (swing > 1.0e-5f) last = m + 1;
    }

    // Overtones that have died away cost nothing any more.
    if (! mallet.isActive() && last < numSounding)
    {
        numSounding = last;
        modes.use (last);
    }

    const float place = std::clamp ((float) octavesFrom (key()) / 2.5f, -1.0f, 1.0f) * c.width;
    const float side = std::clamp (press.pan + place, -1.0f, 1.0f), angle = (side + 1.0f) * (float) (pi / 4);
    aim (left, side == 0.0f ? 1.0f : std::cos (angle) * std::numbers::sqrt2_v<float>, c.samplesPerTick, isFirst);
    aim (right, side == 0.0f ? 1.0f : std::sin (angle) * std::numbers::sqrt2_v<float>, c.samplesPerTick, isFirst);
    isFirst = false;

    loudness = std::min (1.0f, loudest) + (mallet.isActive() ? strength : 0.0f);
    if (loudest < 1.0e-5f && ! mallet.isActive() && ! knock.isActive()) finish();
}

void MalletVoice::render (const Context& c, struck::Piece& out, int samples)
{
    // The tubes stand under the note itself, with its twin if it has one, and carry little of its overtones.
    const bool isSplit = numPartials > 1 && partials[1].ratio == partials[0].ratio;
    float motor = c.motorGain;

    for (int i = 0; i < samples; ++i)
    {
        const float overtones = 1.0f - 0.25f * (1.0f - motor);
        float y = modes.step (mallet.next(), motor, isSplit ? motor : overtones, overtones) + knock.next();
        motor += c.motorStep;
        if (isFading()) y *= fade.next();
        out.left[(std::size_t) i] += y * left.value;
        out.right[(std::size_t) i] += y * right.value;
        left.value += left.step;
        right.value += right.step;
    }

    if (fade.isFinished()) kill();
}
}
