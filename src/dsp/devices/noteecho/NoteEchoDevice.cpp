#include "NoteEchoDevice.h"
#include "dsp/control/TempoSync.h"
#include <cmath>

namespace daw::dsp
{
namespace
{
constexpr ParameterInfo table[]
{
    { .id = "repeats", .name = "Repeats", .min = 1, .max = 16, .defaultValue = 3, .description = "How often a note comes again." },
    { .id = "time", .name = "Time", .max = (float) (noteLengthNames.size() - 1), .defaultValue = (float) noteLengthIndex ("1/8"),
      .choices = noteLengthNames, .description = "From one repeat to the next." },
    { .id = "pitch", .name = "Pitch", .min = -12, .max = 12, .unit = Unit::semitones, .description = "How much higher each repeat is than the last." },
    { .id = "velocity", .name = "Velocity", .min = 10, .max = 120, .defaultValue = 70, .unit = Unit::percent, .description = "How loud each repeat is, compared with the last." },
    { .id = "length", .name = "Length", .min = 10, .max = 200, .defaultValue = 100, .unit = Unit::percent, .description = "How long the repeats are, compared with the note." },
    common::toggle ("inKey", "In Key", false, "Moves repeats to the nearest note of the key."),
    keysetting::follow,
    keysetting::root,
    keysetting::scale,
    common::toggle ("bypass", "Bypass", false, "Passes the notes on as they are."),
};

static_assert (std::size (table) == NoteEchoDevice::numParameters);

int whole (float value)     { return (int) std::lround (value); }
}

NoteEchoDevice::NoteEchoDevice()
{
    for (std::size_t i = 0; i < numParameters; ++i) values[i] = table[i].defaultValue;
}

std::span<const ParameterInfo> NoteEchoDevice::parameters() const   { return table; }

void NoteEchoDevice::reset()
{
    scheduler.reset();
    families.clear();
}

void NoteEchoDevice::play (const NoteEvent& e, const Transport& transport)
{
    const double step = noteLengthBeats (whole (values[time])) * samplesPerBeat (transport.beatsPerMinute, sampleRate);
    const auto key = keysetting::keyFor (transport, values[follow] > 0.5f, whole (values[root]), whole (values[scale]));
    families.start (e, e.pitch, e.velocity, 0);
    float loudness = e.velocity;

    for (int i = 1; i <= whole (values[repeats]); ++i)
    {
        loudness *= values[velocity] * 0.01f;
        float at = e.pitch + (float) (i * whole (values[pitch]));
        if (values[inKey] > 0.5f) at = (float) key.scale.nearest (whole (at), key.root);

        // What nobody would hear, and what a keyboard doesn't have.
        if (loudness * 127.0f < 1.0f || at < 0 || at > 127) break;
        families.start (e, at, loudness, (std::int64_t) std::llround (i * step));
    }
}

void NoteEchoDevice::processNotes (Block& block, NoteOutput& output)
{
    for (auto& e : block.events)
    {
        switch (e.type)
        {
            case NoteEvent::Type::on:   play (e, block.transport); break;

            case NoteEvent::Type::off:
            {
                const auto released = scheduler.now() + e.sampleOffset;
                families.release (e, [&] (std::int64_t start, std::int64_t end)
                {
                    // Only the repeats; the note itself ends when it is let go.
                    return end == released ? 0 : (std::int64_t) ((double) (end - start) * (values[length] * 0.01 - 1.0));
                });
                break;
            }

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
