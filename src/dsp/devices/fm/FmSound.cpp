#include "dsp/devices/fm/FmSound.h"
#include "dsp/core/FastMath.h"
#include "dsp/core/Math.h"
#include <utility>

namespace daw::dsp::fm
{
namespace
{
namespace d = destination;
namespace p = parameter;

constexpr double changeFadeSeconds = 0.010, wholeCycle = 4294967296.0;
constexpr float mostScalingDb = 24;

std::uint32_t toPhase (double cycles)       { return (std::uint32_t) (std::int64_t) ((cycles - std::floor (cycles)) * wholeCycle); }
std::uint8_t bitOf (int i)                  { return (std::uint8_t) (1u << i); }

/** How many sidebands to a side are louder than -80 dB when a sine turns the phase of another. */
double sidebandsOf (double radians)
{
    return radians < 1.0e-3 ? radians * 1000.0 : radians + 4.3 * std::pow (radians, 0.4);
}

/** The strongest feedback, in cycles, whose overtones are gone before they reach the limit. */
double cleanFeedback (double harmonicsBelowLimit)
{
    const double n = std::max (2.0, harmonicsBelowLimit);
    const double needed = std::max (0.25, 8.0 - 1.3333 * std::log (n));
    return std::max (0.05, 1.0 - std::pow (1.06 * needed / n, 0.6667)) / twoPi;
}
}

void FadedSwitch::aim (bool isOn, int samples, float largestStep, bool isFirst, bool hasArrived)
{
    const float goal = isOn ? 1.0f : 0.0f;
    if (isFirst) return ramp.jump (goal);
    const float from = hasArrived ? ramp.target : ramp.value;
    ramp.aim (from + std::clamp (goal - from, -largestStep, largestStep), samples, hasArrived);
}

void FmSound::start (const VoiceContext&, Random& random)
{
    for (auto& o : operators)
    {
        o.envelope.reset();
        o.isAwake = false;
        o.power.ramp.jump (0);
        o.waveIndex = -1;
        o.random = Random (random.bits());
        o.noise = { o.random.bipolar(), o.random.bipolar() };
        o.noisePosition = 0;
        std::fill (std::begin (o.last), std::end (o.last), 0.0f);
        std::fill (std::begin (o.beforeLast), std::end (o.beforeLast), 0.0f);
    }

    hasEnded = mustRetrigger = mustRelease = isReleased = false;
    laidOut = 0;
}

void FmSound::retrigger()       { mustRetrigger = true; isReleased = false; }
void FmSound::release()         { mustRelease = isReleased = true; }

float FmSound::level() const
{
    float loudest = 0;
    for (std::size_t i = 0; i < operators.size(); ++i)
        if ((heard & bitOf ((int) i)) != 0) loudest = std::max (loudest, peakOf (operators[i]) * std::max (operators[i].left.target, operators[i].right.target));
    return std::min (1.0f, loudest);
}

float FmSound::peakOf (const Operator& o) const
{
    return std::max (o.gain.value, o.gain.target) * (o.envelope.isRising() ? 1.0f : (float) o.envelope.level());
}

/** All copies but the first start somewhere else in time, which leaves each its tone. */
void FmSound::startPhases (const VoiceContext& c, double noteHz, Random& random)
{
    std::array<double, maxCopies> later {};
    for (std::size_t n = 1; n < later.size(); ++n) later[n] = (double) random.unipolar();

    for (int i = 0; i < numOperators; ++i)
    {
        auto& o = operators[(std::size_t) i];
        const double at = (double) c.patch->value (p::of (i, p::phase)) / 360.0
                            + (double) (c.patch->value (p::of (i, p::randomPhase)) * 0.01f * random.unipolar());
        for (std::size_t n = 0; n < later.size(); ++n) o.phase[n] = toPhase (at + later[n] * o.hz / noteHz);
    }
}

void FmSound::setTarget (const VoiceContext& c, const Target& to)
{
    const float largestStep = (float) (to.samples / (changeFadeSeconds * c.sampleRate));
    updateUnison (c, to, largestStep);

    for (int i = 0; i < numOperators; ++i)
    {
        auto& o = operators[(std::size_t) i];
        const bool isOn = shared.operators[(std::size_t) i].isOn;

        // One that is switched on during a note starts then, but not once the note has been let go.
        if (o.isAwake ? isOn || ! o.power.isOff() : isOn && ! isReleased) updateOperator (c, to, i, largestStep);
        else o.isAwake = false;
    }

    if (to.isFirst) startPhases (c, pitchToHz (to.pitch), to.random);
    mustRetrigger = mustRelease = false;
    updateModulation (c, to);

    updateGraph();

    const auto widths = limitModulation (c, to.isFirst);

    for (int i = 0; i < numOperators; ++i)
        if (operators[(std::size_t) i].isAwake) updateWave (c, i, widths[(std::size_t) i], to.samples * c.oversampling, largestStep, to.isFirst);
}

void FmSound::updateGraph()
{
    std::uint8_t audible = 0;
    hasEnded = true;

    for (int i = 0; i < numOperators; ++i)
    {
        const auto& o = operators[(std::size_t) i];
        const bool isSounding = o.isAwake && ! o.power.isOff() && (o.left.value != 0.0f || o.left.target != 0.0f || o.right.value != 0.0f || o.right.target != 0.0f);
        if (! isSounding) continue;
        audible = (std::uint8_t) (audible | bitOf (i));
        hasEnded = hasEnded && o.envelope.hasEnded (o.settings);
    }

    Graph::Inputs connected {};

    for (int i = 0; i < numOperators; ++i)
        for (int by = 0; by < numOperators; ++by)
        {
            const auto& index = modulation[(std::size_t) i][(std::size_t) by];

            if ((index.value != 0.0f || index.target != 0.0f) && ! operators[(std::size_t) by].power.isOff())
                connected[(std::size_t) i] = (std::uint8_t) (connected[(std::size_t) i] | bitOf (by));
        }

    if (connected == inputs && audible == heard) return;
    inputs = connected;
    heard = audible;
    graph = Graph::of (inputs, heard);
}

void FmSound::updateUnison (const VoiceContext& c, const Target& to, float largestStep)
{
    const int wanted = c.patch->whole (p::unison);
    const UnisonSpread now { to.destinations[d::unisonDetune], 1.0f, to.destinations[d::unisonBlend] * 0.01f, to.destinations[d::unisonSpread] * 0.01f };

    if (wanted != laidOut || now != spread)
    {
        layout.arrange (wanted, now);
        laidOut = wanted;
        spread = now;
    }

    numCopies = wanted;

    for (int n = 0; n < maxCopies; ++n)
    {
        const auto i = (std::size_t) n;

        for (auto [ramp, side] : { std::pair { &copyLeft[i], layout.left[i] }, std::pair { &copyRight[i], layout.right[i] } })
        {
            const float goal = n < wanted ? side : 0.0f;
            if (to.isFirst) { ramp->jump (goal); continue; }

            const float from = to.hasArrived ? ramp->target : ramp->value;
            ramp->aim (from + std::clamp (goal - from, -largestStep, largestStep), to.samples * c.oversampling, to.hasArrived);
            if (ramp->value != 0.0f || ramp->target != 0.0f) numCopies = std::max (numCopies, n + 1);
        }
    }
}

void FmSound::updateOperator (const VoiceContext& c, const Target& to, int index, float largestStep)
{
    const auto& patch = *c.patch;
    const auto& config = shared.operators[(std::size_t) index];
    auto& o = operators[(std::size_t) index];
    const auto at = [&] (d::Operator which) { return to.destinations[(std::size_t) d::of (index, which)]; };
    const int voiceSamples = to.samples * c.oversampling;
    const bool isFirst = ! std::exchange (o.isAwake, true);

    const double semitones = (double) to.destinations[(std::size_t) (d::operatorPitch + index)] + 0.01 * (double) at (d::detune);
    const double base = config.tuning == Tuning::ratio ? pitchToHz (to.pitch) * (double) at (d::ratio) : (double) patch.value (p::of (index, p::hertz));
    o.hz = base * fastExp2 (semitones / 12.0) + (double) at (d::offset);

    for (std::size_t n = 0; n < (std::size_t) numCopies; ++n)
    {
        const double cycles = std::clamp (o.hz * (double) layout.ratio[(int) n < laidOut ? n : 0] / c.voiceRate(), -0.45, 0.45);
        const auto next = (std::uint32_t) (std::int32_t) std::llround (cycles * wholeCycle);
        if (isFirst)             o.increment[n] = next;
        else if (to.hasArrived)  o.increment[n] = o.nextIncrement[n];
        o.incrementStep[n] = (std::int32_t) (((std::int64_t) (std::int32_t) next - (std::int64_t) (std::int32_t) o.increment[n]) / voiceSamples);
        o.nextIncrement[n] = next;
    }

    updateEnvelope (c, to, index, isFirst);

    // Softer touches and keys away from the center change the level as set.
    const float depth = patch.value (p::of (index, p::velocity)), octaves = (float) (to.pitch - (double) patch.value (p::of (index, p::keyCenter))) / 12.0f;
    const float touch = depth > 0.0f ? -depth * (1.0f - to.velocity) : depth * to.velocity;
    const float key = octaves < 0.0f ? -octaves * patch.value (p::of (index, p::keyBelow)) : octaves * patch.value (p::of (index, p::keyAbove));
    const float set = at (d::level);
    const float gain = set <= silentDb ? 0.0f : o.level (set + std::min (mostScalingDb, touch + key));

    const float strength = 0.5f * shareOf (at (d::output)), side = at (d::pan) * 0.01f, angle = (side + 1.0f) * (float) (pi / 4);
    const float left = side == 0.0f ? strength : strength * std::cos (angle) * std::numbers::sqrt2_v<float>;
    const float right = side == 0.0f ? strength : strength * std::sin (angle) * std::numbers::sqrt2_v<float>;

    o.power.aim (config.isOn, voiceSamples, largestStep, to.isFirst, to.hasArrived);
    o.noiseShare.aim (config.wave == wave::noise, voiceSamples, largestStep, isFirst, to.hasArrived);
    for (std::size_t b = 0; b < numBuses; ++b) o.bus[b].aim (config.toBus[b], voiceSamples, largestStep, isFirst, to.hasArrived);

    for (auto [ramp, goal] : { std::pair { &o.gain, gain }, std::pair { &o.left, left }, std::pair { &o.right, right } })
    {
        if (isFirst) ramp->jump (goal);
        else         ramp->aim (goal, voiceSamples, to.hasArrived);
    }
}

void FmSound::updateEnvelope (const VoiceContext& c, const Target& to, int index, bool isFirst)
{
    const auto& patch = *c.patch;
    auto& o = operators[(std::size_t) index];
    auto& e = o.settings;
    const auto at = [&] (d::Operator which) { return to.destinations[(std::size_t) d::of (index, which)]; };
    const auto set = [&] (p::Operator which) { return patch.value (p::of (index, which)); };

    const double faster = (double) set (p::keyTimes) * 0.01 * (to.pitch - 60.0) / 12.0;
    const double attackRate = c.sampleRate * fastExp2 (-faster), rate = attackRate * (double) to.destinations[d::times] * 0.01;
    const auto samples = [] (float seconds, double perSecond) { return (int) std::min (2.0e9, std::round ((double) seconds * perSecond)); };
    const auto optional = [&] (p::Operator which, double perSecond)
    {
        const float seconds = set (which);
        return seconds <= parameterTable().info[(std::size_t) p::of (index, which)].min ? 0 : samples (seconds, perSecond);
    };

    e.start = (double) o.start (set (p::start));
    e.delay = optional (p::delay, attackRate);
    e.attack = samples (at (d::attack), attackRate);
    e.hold = optional (p::hold, rate);
    e.decay = samples (at (d::decay), rate);
    e.knee = (double) o.knee (set (p::knee));
    e.slope = samples (set (p::slope), rate);
    e.sustain = (double) o.sustain (at (d::sustain));
    e.release = samples (at (d::release), rate);
    e.attackBend = EnvelopeSettings::analogAttack + 0.065 * (double) set (p::attackCurve);
    e.fallBend = 5.0 + 0.05 * (double) set (p::decayCurve);
    e.sustainFollow = 200.0 / c.sampleRate;
    e.isLooped = patch.whole (p::of (index, p::loop)) == 1;

    if (isFirst)             o.envelope.startAfresh (e);
    else if (mustRetrigger)  o.envelope.start (e);
    if (mustRelease)         o.envelope.release (e);
}

void FmSound::updateModulation (const VoiceContext& c, const Target& to)
{
    const float brightness = to.destinations[d::brightness] * 0.01f;

    for (int i = 0; i < numOperators; ++i)
        for (int by = 0; by < numOperators; ++by)
        {
            if (! operators[(std::size_t) i].isAwake || ! operators[(std::size_t) by].isAwake)
            {
                modulation[(std::size_t) i][(std::size_t) by].jump (0);
                continue;
            }

            const float amount = to.destinations[(std::size_t) d::modulation (i, by)];
            auto& index = modulation[(std::size_t) i][(std::size_t) by];
            const float goal = amount == 0.0f || isNoise (i) ? 0.0f : shareOf (amount) * brightness * (i == by ? feedbackDepth : modulationDepth);

            // The rest of the ramp is worked out once it is known how much of this can stay.
            if (to.hasArrived || to.isFirst) index.value = index.target;
            index.target = goal;
            index.step = 1.0f / (float) (to.samples * c.oversampling);
        }
}

/** What is only heard may reach up to where it folds back below 20 kHz. What modulates others has to stay
    below half the sample rate, because they would bring down what has folded back anywhere. */
double FmSound::limitFor (const VoiceContext& c, int index) const
{
    for (std::size_t to = 0; to < inputs.size(); ++to)
        if ((inputs[to] & bitOf (index)) != 0) return 0.5 * c.voiceRate();

    return c.harmonicLimitHz;
}

std::array<double, numOperators> FmSound::limitModulation (const VoiceContext& c, bool isFirst)
{
    // How fast the phase of each operator runs at most, and how far up its spectrum reaches.
    std::array<double, numOperators> speeds, widths, depths;

    for (std::size_t i = 0; i < speeds.size(); ++i)
        speeds[i] = widths[i] = std::abs (operators[i].hz);

    const auto visit = [&] (int index)
    {
        const auto i = (std::size_t) index;
        auto& to = modulation[i];
        const double own = std::abs (operators[i].hz);
        const double limit = limitFor (c, index), room = std::max (0.0, limit - own);
        double speed = own, reach = 0;

        for (std::size_t by = 0; by < speeds.size(); ++by)
            depths[by] = by == i ? 0.0 : twoPi * (double) (to[by].target * peakOf (operators[by]));

        const auto reachAt = [&] (double share)
        {
            double sum = 0;
            for (std::size_t by = 0; by < speeds.size(); ++by) if (depths[by] > 0.0) sum += sidebandsOf (depths[by] * share) * speeds[by];
            return sum;
        };

        double share = 1;
        reach = reachAt (1);

        // Weaker modulation has fewer sidebands, though not in proportion.
        for (int round = 0; round < 4 && reach > room; ++round)
        {
            share *= room / reach;
            reach = reachAt (share);
        }

        for (std::size_t by = 0; by < speeds.size(); ++by)
        {
            speed += depths[by] * share * speeds[by];
            if (share < 1.0 && by != i) to[by].target *= (float) share;
        }

        if (auto& feedback = to[i]; feedback.target != 0.0f)
        {
            const double strongest = cleanFeedback (limit / std::max (1.0, speed));
            feedback.target *= (float) std::min (1.0, strongest * twoPi);
        }

        speeds[i] = speed;
        widths[i] = own + reach;
    };

    // Within a circle the first pass has nothing to go by yet, and a second one is close enough.
    for (int round = 0; round < 2; ++round)
        for (int n = 0; n < graph.numSteps; ++n)
        {
            const auto& step = graph.steps[(std::size_t) n];
            if (round > 0 && step.numMembers == 1) continue;
            for (int m = 0; m < step.numMembers; ++m) visit (step.members[(std::size_t) m]);
        }

    for (auto& row : modulation)
        for (auto& index : row)
        {
            if (isFirst) index.jump (index.target);
            else         index.step *= index.target - index.value;
        }

    return widths;
}

void FmSound::updateWave (const VoiceContext& c, int index, double width, int samples, float largestStep, bool isFirst)
{
    auto& o = operators[(std::size_t) index];
    const int chosen = shared.operators[(std::size_t) index].wave, wanted = chosen != wave::noise ? chosen : std::max (0, o.waveIndex);
    const double limit = limitFor (c, index);
    auto& w = o.wave;

    const auto viewOf = [] (int waveIndex, int level) -> WaveView
    {
        if (waveIndex == wave::sine) return {};
        return { waves().level (level), waveIndex };
    };

    // Rather a little dull than back and forth between two bandwidths.
    int level = Wavetable::levelFor (width, limit);
    if (! isFirst && level < o.tableLevel) level = std::min (o.tableLevel, Wavetable::levelFor (width * 1.1, limit));

    if (isFirst || o.waveIndex < 0)
    {
        o.waveIndex = wanted;
        o.tableLevel = level;
        w = { viewOf (wanted, level), {}, 1.0f, 0.0f };
        return;
    }

    w.share = std::min (1.0f, w.share);
    if (w.share >= 1.0f - 1.0e-4f) { w.share = 1; w.step = 0; }

    if (w.share < 1.0f)
    {
        w.step = std::min (w.step, (1.0f - w.share) / (float) samples);
        return;
    }

    if (wanted == o.waveIndex && (level == o.tableLevel || w.now.isSine())) return;

    // Another waveform takes a moment to come in, another bandwidth only this ramp.
    w.before = w.now;
    w.now = viewOf (wanted, level);
    w.share = 0;
    w.step = wanted == o.waveIndex ? 1.0f / (float) samples : std::min (1.0f, largestStep) / (float) samples;
    o.waveIndex = wanted;
    o.tableLevel = level;
}
}
