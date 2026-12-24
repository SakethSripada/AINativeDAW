#include "Shapes.h"
#include "dsp/core/Random.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace daw::modulation
{
namespace
{
constexpr double twoPi = 2.0 * std::numbers::pi;

const CycleShape& straightShape (LfoShape shape)
{
    static const CycleShape triangle { { { 0, 0 }, { 0.25, 1 }, { 0.75, -1 }, { 1, 0 } } }, up { { { 0, -1 }, { 1, 1 } } },
                            down { { { 0, 1 }, { 1, -1 } } }, square { { { 0, 1 }, { 0.5, 1 }, { 0.5, -1 }, { 1, -1 } } };

    switch (shape)
    {
        case LfoShape::sawUp:       return up;
        case LfoShape::sawDown:     return down;
        case LfoShape::square:      return square;
        default:                    return triangle;
    }
}

double drawn (int seed, std::int64_t step)      { return dsp::Random::hash ((std::uint64_t) seed, (std::uint64_t) step); }

/** One of the random shapes within a cycle, and its area up to there. */
double randomIn (int seed, std::int64_t cycle, double x, bool isSmooth)
{
    const double a = drawn (seed, cycle);
    return isSmooth ? a + (drawn (seed, cycle + 1) - a) * x * x * (3.0 - 2.0 * x) : a;
}

double randomArea (int seed, std::int64_t cycle, double x, bool isSmooth)
{
    const double a = drawn (seed, cycle);
    return a * x + (isSmooth ? (drawn (seed, cycle + 1) - a) * x * x * x * (1.0 - 0.5 * x) : 0.0);
}

double averageOfRandom (int seed, double from, double to, bool isSmooth)
{
    const auto first = (std::int64_t) std::floor (from), last = (std::int64_t) std::floor (to);
    double area = randomArea (seed, last, to - (double) last, isSmooth) - randomArea (seed, first, from - (double) first, isSmooth);
    for (auto cycle = first; cycle < last; ++cycle) area += randomArea (seed, cycle, 1.0, isSmooth);
    return area / (to - from);
}
}

int notesStarted (std::span<const SongNote> notes, double time)
{
    return (int) (std::ranges::upper_bound (notes, time, {}, &SongNote::start) - notes.begin());
}

double withSwing (double cycles, double swing)
{
    if (swing == 0.0) return cycles;
    const double pair = 2.0 * std::floor (cycles / 2.0), x = cycles - pair, longer = 1.0 + swing;
    return pair + (x < longer ? x / longer : 1.0 + (x - longer) / (1.0 - swing));
}

double cycleValue (LfoShape shape, const CycleShape* custom, int seed, double cycles, double width)
{
    // Below this the difference of two areas has too few digits left.
    const bool isAveraged = width > 1.0e-9;
    const double from = cycles - width * 0.5, to = cycles + width * 0.5, x = cycles - std::floor (cycles);

    if (shape == LfoShape::random || shape == LfoShape::smoothRandom)
    {
        const bool isSmooth = shape == LfoShape::smoothRandom;
        return isAveraged ? averageOfRandom (seed, from, std::min (to, from + 1000.0), isSmooth) : randomIn (seed, (std::int64_t) std::floor (cycles), x, isSmooth);
    }

    if (shape == LfoShape::sine)
    {
        // The average of a sine is a smaller sine.
        const double angle = std::numbers::pi * width;
        return std::sin (twoPi * x) * (isAveraged ? std::sin (angle) / angle : 1.0);
    }

    if (shape == LfoShape::custom && custom == nullptr) return 0.0;
    const auto& line = shape == LfoShape::custom ? *custom : straightShape (shape);
    if (! isAveraged) return line.value (x);

    // Counted from nearby, because digits are lost in large numbers.
    const double near = std::floor (from);
    return (line.integral (to - near) - line.integral (from - near)) / width;
}

double stepValue (std::span<const float> steps, double position, double glide)
{
    if (steps.empty()) return 0.0;
    const auto size = (std::int64_t) steps.size();
    const auto step = (std::int64_t) std::floor (position);
    const auto at = [&] (std::int64_t i) { return (double) steps[(std::size_t) (((i % size) + size) % size)]; };
    const double x = position - (double) step;
    return x < glide ? at (step - 1) + (at (step) - at (step - 1)) * x / glide : at (step);
}

double randomValue (const RandomSettings& s, double position)
{
    const auto valueOf = [&] (std::int64_t step)
    {
        // A step without a new value keeps an older one. At so low a chance nobody notices that
        // the search ends.
        for (int i = 0; i < 256 && (dsp::Random::hash ((std::uint64_t) s.seed + 0x10000, (std::uint64_t) step) + 1.0) * 0.5 >= s.chance; ++i) --step;

        const double value = drawn (s.seed, step);
        if (s.levels < 2) return value;
        const double last = s.levels - 1;
        return std::min (last, std::floor ((value + 1.0) * 0.5 * s.levels)) / last * 2.0 - 1.0;
    };

    const auto step = (std::int64_t) std::floor (position);
    const double x = position - (double) step, value = valueOf (step);
    if (x >= s.glide) return value;
    const double before = valueOf (step - 1);
    return before + (value - before) * x / s.glide;
}

//==============================================================================
namespace
{
/** Falls quickly at first and arrives after exactly one length. */
double falling (double part)
{
    constexpr double steepness = 5.0;
    static const double end = std::exp (-steepness);
    return part >= 1.0 ? 0.0 : (std::exp (-steepness * part) - end) / (1.0 - end);
}

/** Where one note has the envelope: its own level, and how much is left of the one before. */
struct Stage { double level = 0, carried = 0; };

Stage stageOf (const EnvelopeSettings& s, const SongNote& note, double time)
{
    const double age = std::min (time, note.end) - note.start, sinceTop = age - s.attack - s.hold;
    const double fade = time > note.end ? falling ((time - note.end) / s.release) : 1.0;

    // The attack rises from the level it finds, so a share of that is still in it.
    if (age < s.attack) return { fade * age / s.attack, fade * (1.0 - age / s.attack) };
    return { fade * (sinceTop <= 0.0 ? 1.0 : s.sustain + (1.0 - s.sustain) * falling (sinceTop / s.decay)), 0.0 };
}
}

std::vector<SongNote> heldTogether (std::vector<SongNote> notes)
{
    double end = 0;
    for (auto& note : notes) end = note.end = std::max (end, note.end);
    return notes;
}

double envelopeValue (const EnvelopeSettings& s, std::span<const SongNote> notes, double time)
{
    // A delay moves the whole envelope, so that a short note still sounds.
    time -= s.delay;

    // Back through the notes for as long as one of them can still be heard in the next.
    constexpr double inaudible = 1.0e-6;
    double value = 0, share = 1;

    for (int i = notesStarted (notes, time); --i >= 0 && share > inaudible;)
    {
        const auto stage = stageOf (s, notes[(std::size_t) i], time);
        value += share * stage.level;
        share *= stage.carried;
        time = notes[(std::size_t) i].start;
    }

    return value;
}

double notesValue (const NotesSettings& s, std::span<const SongNote> notes, double time)
{
    const auto valueOf = [&] (int index) -> double
    {
        if (index < 0) return 0.0;
        const auto& note = notes[(std::size_t) index];
        if (s.follow == NotesFollow::count) return s.count > 1 ? (double) (index % s.count) / (s.count - 1) : 0.0;
        if (s.follow == NotesFollow::velocity) return note.velocity / 127.0;
        const double range = s.high - s.low;
        return range != 0.0 ? std::clamp ((note.pitch - s.low) / range, 0.0, 1.0) : 0.0;
    };

    const int index = notesStarted (notes, time) - 1;
    const double value = valueOf (index);
    if (index < 1) return value;
    const double age = time - notes[(std::size_t) index].start;
    if (age >= s.glide) return value;
    const double before = valueOf (index - 1);
    return before + (value - before) * age / s.glide;
}
}
