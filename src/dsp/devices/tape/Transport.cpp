#include "Transport.h"

namespace daw::dsp::tape
{
namespace
{
constexpr double mostWow = 0.015, mostFlutter = 0.006;  // share of the speed
constexpr double slowestWow = 0.5;                      // Hz, which decides how much delay is needed

struct Motor { double wowHz, wowSteady, flutterHz; };

/** How regular the wow is, and what turns how fast. */
Motor motorOf (Medium kind)
{
    switch (kind)
    {
        case Medium::cassette:  return { 0.9, 0.35, 6.3 };
        case Medium::record:    return { Transport::turnHz, 0.85, 10.5 };
        case Medium::reel:      break;
    }
    return { 0.65, 0.6, 9.1 };
}
}

float Transport::Dropout::next()
{
    if (position >= length) return 0;
    const float t = (float) ++position / (float) length;
    return depth * std::min (1.0f, 4.0f * std::min (t, 1.0f - t));
}

void Transport::prepare (double rate)
{
    sampleRate = rate;
    const double swing = mostWow / (twoPi * slowestWow) * sampleRate;
    middle = (int) std::ceil (swing * 1.1 + SincDelayLine::minInterpolatedDelay + 2);
    for (auto& line : lines) line.prepare (2 * middle + SincDelayLine::maxRun);
    for (auto* s : { &wowDepth, &flutterDepth, &wowHz, &wowSteady, &flutterHz }) s->prepare (sampleRate / tick, 0.2);
    dull = onePoleCoefficient (1 / (twoPi * 1800), sampleRate);
}

void Transport::set (const Values& v)
{
    kind = (Medium) (int) v[medium];
    const auto motor = motorOf (kind);
    const auto squared = [] (float percent) { return percent * 0.01f * (0.4f + 0.006f * percent); };        // finer at the start
    wowHz.setTarget ((float) motor.wowHz);
    wowSteady.setTarget ((float) motor.wowSteady);
    flutterHz.setTarget ((float) motor.flutterHz);
    wowAmount = squared (v[wow]);
    flutterAmount = squared (v[flutter]);
    dropoutAmount = v[Parameter::dropouts] * 0.01f;
    wowDepth.setTarget ((float) (wowAmount * mostWow / (twoPi * motor.wowHz) * sampleRate));
    flutterDepth.setTarget ((float) (flutterAmount * mostFlutter / (twoPi * motor.flutterHz) * sampleRate));
}

void Transport::reset (const Values& v)
{
    set (v);
    for (auto* s : { &wowDepth, &flutterDepth, &wowHz, &wowSteady, &flutterHz }) s->snap (s->targetValue());
    wowPhase = 0;
    flutterPhases = {};
    for (std::size_t i = 0; i < wander.size(); ++i) wander[i].reset ((std::uint32_t) i + 31);
    random = Random (21);
    dropouts = {};
    for (auto& line : lines) line.reset();
    delay = delayGoal = middle;
    delayStep = 0;
    level = { 1, 1 };
    levelStep = low = {};
    untilTick = 0;
    shownCents = 0;
    shownContact = 1;
}

void Transport::beginTick()
{
    const Motor motor { wowHz.next(), wowSteady.next(), flutterHz.next() };
    const double seconds = tick / sampleRate;
    const auto turn = [&] (double& phase, double hz) { phase += hz * seconds; phase -= std::floor (phase); return std::sin (twoPi * phase); };

    const double regular = turn (wowPhase, motor.wowHz), irregular = wander[0].advance ((float) (motor.wowHz * 1.6 * seconds));
    const double waver = motor.wowSteady * regular + (1 - motor.wowSteady) * irregular;
    const double tremble = 0.5 * turn (flutterPhases[0], motor.flutterHz) + 0.25 * turn (flutterPhases[1], motor.flutterHz * 2.63) + 0.25 * wander[1].advance ((float) (55 * seconds));

    const double before = delayGoal;
    delay = delayGoal;
    delayGoal = middle + wowDepth.next() * waver + flutterDepth.next() * tremble;
    delayStep = (delayGoal - delay) / tick;
    shownCents = (float) (-1200 * std::log2 (std::max (0.5, 1 + (delayGoal - before) / tick)));

    // Damage passes both tracks, but seldom hits them equally.
    for (std::size_t c = 0; c < 2; ++c)
    {
        auto& d = dropouts[c];
        if (d.position >= d.length && random.unipolar() < dropoutAmount * 2.5f * (float) seconds)
        {
            const float size = random.unipolar();
            d = { std::max (4, (int) ((0.015 + 0.16 * size * size) / seconds)), 0, dropoutAmount * (0.35f + 0.65f * random.unipolar()) };
            if (auto& other = dropouts[1 - c]; other.position >= other.length && random.unipolar() < 0.7f) other = { d.length, 0, d.depth * random.unipolar() };
        }
    }

    float lost = 0;
    for (std::size_t c = 0; c < 2; ++c)
    {
        const float loss = dropouts[c].next();
        levelStep[c] = (1 - loss - level[c]) / tick;
        lost = std::max (lost, loss);
    }
    shownContact = 1 - lost;
}

void Transport::process (float* left, float* right, int numSamples)
{
    const std::array<float*, 2> audio { left, right };

    for (int n = 0; n < numSamples; ++n)
    {
        if (untilTick == 0)
        {
            untilTick = tick;
            beginTick();
        }

        --untilTick;
        const double at = std::abs (delay - middle) < 1.0e-9 ? middle : delay;
        delay += delayStep;

        for (std::size_t c = 0; c < 2; ++c)
        {
            lines[c].push (audio[c][n]);
            const float x = lines[c].read (at);
            level[c] += levelStep[c];
            low[c] += (x - low[c]) * (float) dull;

            // Highs go first, and the whole level only when little contact is left.
            const float contact = std::abs (1 - level[c]) < 1.0e-5f ? 1.0f : level[c];
            audio[c][n] = contact == 1.0f ? x : std::min (1.0f, 0.15f + 1.2f * contact) * (low[c] + contact * contact * (x - low[c]));
        }
    }
}
}
