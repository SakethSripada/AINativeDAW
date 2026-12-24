#include "HumaniseDevice.h"
#include "dsp/core/Random.h"
#include "dsp/devices/CommonParameters.h"
#include <cmath>

namespace daw::dsp
{
namespace
{
constexpr ParameterInfo table[]
{
    { .id = "time", .name = "Time", .max = 50, .defaultValue = 12, .unit = Unit::milliseconds, .description = "How late a note can be. None is early." },
    { .id = "velocity", .name = "Velocity", .max = 40, .defaultValue = 6, .description = "How far the velocity of a note can be from what was played, out of 127." },
    { .id = "length", .name = "Length", .max = 30, .unit = Unit::percent, .description = "How much longer a note can be." },
    { .id = "chance", .name = "Chance", .max = 100, .defaultValue = 100, .unit = Unit::percent, .description = "How many of the notes are played." },
    { .id = "drift", .name = "Drift", .max = 100, .defaultValue = 50, .unit = Unit::percent,
      .description = "At 0 every note goes its own way; higher, the playing slowly drags and catches up." },
    { .id = "seed", .name = "Seed", .min = 1, .max = 100, .defaultValue = 1, .description = "Another number gives another performance.", .automatable = false },
    common::toggle ("bypass", "Bypass", false, "Passes the notes on as they are."),
};

static_assert (std::size (table) == HumaniseDevice::numParameters);

/** Different uses of one place in the song. */
enum Purpose : std::uint64_t { timing = 1, sway, loudness, ending, choosing };

std::uint64_t indexFor (std::int64_t step, int pitch)       { return (std::uint64_t) step * 128 + (std::uint64_t) pitch; }

/** Close to a bell curve, from -1 to 1, where the ends are two standard deviations away. */
double bell (std::uint64_t seed, std::uint64_t index)
{
    double sum = 0;
    for (std::uint64_t i = 0; i < 4; ++i) sum += Random::hash (seed, index * 4 + i);
    return std::clamp (sum * std::sqrt (3.0 / 4.0) * 0.5, -1.0, 1.0);
}
}

HumaniseDevice::HumaniseDevice()
{
    for (std::size_t i = 0; i < numParameters; ++i) values[i] = table[i].defaultValue;
}

std::span<const ParameterInfo> HumaniseDevice::parameters() const   { return table; }

void HumaniseDevice::reset()
{
    scheduler.reset();
    families.clear();
    playedByHand = 0;
}

double HumaniseDevice::lateness (std::uint64_t seed, std::int64_t step, int pitch, double drift)
{
    // The sway is noise that remembers: each value is a times the last and some of its own. Added up
    // from the start of the memory each time, it doesn't matter where playback began.
    constexpr int memory = 24;
    const double a = 0.85 * drift, own = std::sqrt (1.0 - a * a);
    double together = 0;
    for (int i = memory; --i >= 0;) together = a * together + own * bell (seed * 16 + sway, (std::uint64_t) (step - i));

    const double alone = bell (seed * 16 + timing, indexFor (step, pitch));
    const double mixed = std::sqrt (drift) * together + std::sqrt (1.0 - drift) * alone;
    return std::clamp (0.5 + 0.5 * mixed, 0.0, 1.0);
}

void HumaniseDevice::play (const NoteEvent& e, const Transport& transport)
{
    // Sixteenths, with the boundary between them, so that a late or early note stays in its own.
    const double beat = transport.beatPosition + e.sampleOffset * transport.beatsPerMinute / (60.0 * sampleRate);
    const auto step = transport.isPlaying ? (std::int64_t) std::floor (beat * 4.0 + 0.5) : playedByHand++;
    const auto number = (std::uint64_t) std::lround (values[seed]);
    const int pitch = std::clamp ((int) std::lround (e.pitch), 0, 127);
    const auto random = [&] (Purpose purpose) { return (double) Random::hash (number * 16 + purpose, indexFor (step, pitch)); };

    if (random (choosing) * 50.0 + 50.0 >= values[chance]) return;

    const double late = lateness (number, step, pitch, values[drift] * 0.01) * values[time] * 0.001 * sampleRate;
    const double louder = bell (number * 16 + loudness, indexFor (step, pitch)) * values[velocity] / 127.0;
    families.start (e, e.pitch, e.velocity + (float) louder, (std::int64_t) std::llround (late));
}

void HumaniseDevice::processNotes (Block& block, NoteOutput& output)
{
    for (auto& e : block.events)
    {
        switch (e.type)
        {
            case NoteEvent::Type::on:   play (e, block.transport); break;

            case NoteEvent::Type::off:
                families.release (e, [&] (std::int64_t start, std::int64_t end)
                {
                    const double more = 0.5 + 0.5 * Random::hash ((std::uint64_t) std::lround (values[seed]) * 16 + ending, (std::uint64_t) (end - start));
                    return (std::int64_t) ((double) (end - start) * more * values[length] * 0.01);
                });
                break;

            case NoteEvent::Type::allOff:
                scheduler.endAll (e.sampleOffset, output);
                families.clear();
                break;

            default: families.change (e); break;
        }
    }

    scheduler.send (block.numSamples, output);
}
}
