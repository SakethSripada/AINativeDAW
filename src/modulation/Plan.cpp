#include "Plan.h"
#include "dsp/control/Lfo.h"
#include "dsp/core/Math.h"

#ifdef _WIN32
 #include <malloc.h>
#else
 #include <alloca.h>
#endif

namespace daw::modulation
{
namespace
{
float automatedLevel (const std::vector<Plan::Point>& points, double seconds)
{
    const auto next = std::ranges::upper_bound (points, seconds, {}, &Plan::Point::seconds);
    if (next == points.begin()) return points.front().level;
    if (next == points.end()) return points.back().level;
    const auto& a = *std::prev (next);
    return a.level + (next->level - a.level) * (float) bentShape ((seconds - a.seconds) / (next->seconds - a.seconds), a.bend);
}

double polarised (double value, bool isUpOnly)     { return isUpOnly ? 0.5 + 0.5 * value : value; }

/** Starts after the delay and grows from there. */
double fadeIn (double age, double delay, double rise)
{
    if (age < delay) return 0.0;
    return age - delay < rise ? (age - delay) / rise : 1.0;
}
}

template <typename Function>
auto Plan::with (const Moment& moment, Function&& function) const
{
    // The audio thread can't allocate, and a few hundred numbers fit on its stack.
    const auto size = sources.size() - 1;
    Now now { moment, { static_cast<float*> (alloca (sizeof (float) * (size + 1))), size } };
    for (std::size_t i = 0; i < size; ++i) now.values[i] = (float) valueOf (sources[i], now);
    return function (now);
}

float Plan::valueAt (const Moment& moment) const
{
    return with (moment, [this] (const Now& now) { return (float) valueOf (sources.back(), now); });
}

double Plan::movingSetting (const Setting& s, const Now& moment) const
{
    float level = s.points.empty() ? s.level : automatedLevel (s.points, moment.seconds);

    for (auto& route : s.routes)
        level += te::AutomatableParameter::mapModifierValue (moment.values[route.source], route.offset, route.amount, route.bend);

    return s.range.snapToLegalValue (s.range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, level)));
}

double Plan::valueOf (const Source& source, const Now& moment) const
{
    switch (source.type)
    {
        case Type::lfo:         return lfo (source, moment);
        case Type::steps:       return steps (source, moment);
        case Type::envelope:    return envelope (source, moment);
        case Type::follower:    return follower (source, moment);
        case Type::random:      return random (source, moment);
        case Type::notes:       return notes (source, moment);
        case Type::macro:       return setting (source, MacroParameter::value, moment) / 100.0;
    }

    return 0.0;
}

Plan::Cycles Plan::cyclesAt (const Clock& clock, const Moment& moment) const
{
    if (! clock.isSynced) return { (moment.seconds + moment.sinceStop) * clock.hertz, clock.hertz };

    te::tempo::Sequence::Position position (tempo);
    position.set (te::TimePosition::fromSeconds (moment.seconds));
    const double perSecond = position.getTempo() / 60.0 / clock.beats;
    return { position.getPPQTime() / clock.beats + moment.sinceStop * perSecond, perSecond };
}

//==============================================================================
double Plan::lfo (const Source& s, const Now& moment) const
{
    using P = LfoParameter;
    const auto get = [&] (int index) { return setting (s, index, moment); };
    const Clock clock { get (P::sync) > 0.5, dsp::LfoLength::beats ((int) get (P::length)), get (P::rate) };
    double startCycles = 0, startSeconds = 0;

    // Without the song there are no notes to wait for, so it just runs.
    if (get (P::start) > 0.5 && moment.sinceStop == 0)
    {
        const int started = notesStarted (*s.notes, moment.seconds);
        if (started == 0) return 0.0;
        startSeconds = (*s.notes)[(std::size_t) started - 1].start;
        startCycles = cyclesAt (clock, { startSeconds }).passed;
    }

    const double amount = moment.sinceStop > 0 ? 1.0 : fadeIn (moment.seconds - startSeconds, get (P::delay), get (P::rise));
    if (amount == 0.0) return 0.0;

    const double origin = get (P::phase) / 100.0 - startCycles, swing = get (P::swing) / 100.0, half = get (P::smooth) * 0.0005;
    const auto cycles = cyclesAt (clock, moment);
    const auto cyclesNow = [&] (double offset) { return withSwing (cycles.passed + offset * cycles.perSecond + origin, swing); };
    const double width = half > 0.0 ? cyclesNow (half) - cyclesNow (-half) : 0.0;
    const double value = cycleValue ((LfoShape) (int) get (P::shape), s.curve ? &*s.curve : nullptr, (int) get (P::seed), cyclesNow (0), width);
    return amount * polarised (value, get (P::polarity) > 0.5);
}

double Plan::steps (const Source& s, const Now& moment) const
{
    using P = StepsParameter;
    const Clock clock { true, dsp::LfoLength::beats ((int) setting (s, P::length, moment)) };
    double start = 0;

    if (setting (s, P::start, moment) > 0.5 && moment.sinceStop == 0)
    {
        const int started = notesStarted (*s.notes, moment.seconds);
        if (started == 0) return 0.0;
        start = cyclesAt (clock, { (*s.notes)[(std::size_t) started - 1].start }).passed;
    }

    return stepValue (s.steps, cyclesAt (clock, moment).passed - start, setting (s, P::glide, moment) / 100.0);
}

double Plan::random (const Source& s, const Now& moment) const
{
    using P = RandomParameter;
    const auto get = [&] (int index) { return setting (s, index, moment); };
    const Clock clock { get (P::sync) > 0.5, dsp::LfoLength::beats ((int) get (P::length)), get (P::rate) };
    const RandomSettings settings { (int) get (P::seed), get (P::smooth) / 100.0, get (P::chance) / 100.0, juce::roundToInt (get (P::levels)) };
    return polarised (randomValue (settings, cyclesAt (clock, moment).passed), get (P::polarity) > 0.5);
}

double Plan::envelope (const Source& s, const Now& moment) const
{
    using P = EnvelopeParameter;
    const auto get = [&] (int index) { return setting (s, index, moment); };
    const EnvelopeSettings settings { .delay = get (P::delay), .attack = get (P::attack) / 1000.0, .hold = get (P::hold) / 1000.0,
                                      .decay = get (P::decay) / 1000.0, .release = get (P::release) / 1000.0, .sustain = get (P::sustain) / 100.0 };
    return envelopeValue (settings, *s.notes, moment.seconds);
}

double Plan::notes (const Source& s, const Now& moment) const
{
    using P = NotesParameter;
    const auto get = [&] (int index) { return setting (s, index, moment); };
    const NotesSettings settings { (NotesFollow) (int) get (P::follow), get (P::low), get (P::high), juce::roundToInt (get (P::count)), get (P::glide) / 1000.0 };
    return notesValue (settings, *s.notes, moment.seconds);
}

double Plan::follower (const Source& s, const Moment& moment) const
{
    const Published<FollowerTaps::List>::Reader taps (s.taps->list);
    if (taps.get() == nullptr) return 0.0;

    for (auto& [device, tap] : *taps.get())
        if (device == moment.device)
            return moment.sinceStop > 0 ? tap->latestLevel() : tap->levelAt ((std::int64_t) std::llround (moment.seconds * tap->rate()));

    return 0.0;
}

FollowerSettings Plan::followerSettingsAt (const Moment& moment) const
{
    return with (moment, [this] (const Now& now) -> FollowerSettings
    {
        using P = FollowerParameter;
        const auto get = [&] (int index) { return setting (sources.back(), index, now); };
        return { .gain = juce::Decibels::decibelsToGain ((float) get (P::gain), -100.0f),
                 .attack = get (P::attack) / 1000.0, .hold = get (P::hold) / 1000.0, .release = get (P::release) / 1000.0,
                 .lowCut = (float) get (P::lowCut), .highCut = (float) get (P::highCut), .mode = (FollowerMode) (int) get (P::mode) };
    });
}
}
