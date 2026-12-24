#include "ChordDevice.h"
#include <cmath>
#include <utility>

namespace daw::dsp
{
namespace
{
constexpr std::size_t numShapes = 28;

/** "Own Notes", then the names of chordShapes() in the same order. */
constexpr std::array<std::string_view, numShapes + 1> typeNames
{
    "Own Notes", "Major", "Minor", "Diminished", "Augmented", "Suspended Second", "Suspended Fourth", "Fifth", "Sixth", "Minor Sixth", "Seventh",
    "Major Seventh", "Minor Seventh", "Minor Major Seventh", "Half Diminished", "Diminished Seventh", "Augmented Seventh", "Seventh Suspended Fourth",
    "Added Ninth", "Minor Added Ninth", "Sixth and Ninth", "Ninth", "Major Ninth", "Minor Ninth", "Eleventh", "Minor Eleventh", "Thirteenth",
    "Major Thirteenth", "Minor Thirteenth"
};

constexpr std::string_view directionNames[] { "Up", "Down", "Alternate" };

constexpr ParameterInfo ownNote (std::string_view id, std::string_view name)
{
    return { .id = id, .name = name, .min = -36, .max = 36, .unit = Unit::semitones,
             .description = "A note this far from the key when the type is Own Notes; 0 for none." };
}

constexpr ParameterInfo table[]
{
    { .id = "type", .name = "Type", .max = (float) numShapes, .defaultValue = 1, .choices = typeNames, .description = "Which chord each key plays." },
    common::toggle ("inKey", "In Key", false, "Builds each chord from the notes of the key; the type then only says how many notes it has."),
    { .id = "inversion", .name = "Inversion", .min = -3, .max = 3, .description = "Moves the lowest notes up an octave, or below 0 the highest ones down." },
    { .id = "spread", .name = "Spread", .max = 3, .description = "Opens the chord over this many more octaves." },
    { .id = "strum", .name = "Strum", .max = 500, .unit = Unit::milliseconds, .description = "Time from the first note of a chord to the last." },
    common::choice ("direction", "Direction", directionNames, 0, "Which end of the chord a strum starts at."),
    { .id = "tilt", .name = "Tilt", .min = -100, .max = 100, .unit = Unit::percent, .description = "Makes the first notes quieter, or below 0 the last ones." },
    ownNote ("note1", "Note 1"), ownNote ("note2", "Note 2"), ownNote ("note3", "Note 3"),
    ownNote ("note4", "Note 4"), ownNote ("note5", "Note 5"), ownNote ("note6", "Note 6"),
    keysetting::follow,
    keysetting::root,
    keysetting::scale,
    common::toggle ("bypass", "Bypass", false, "Passes the notes on as they are."),
};

static_assert (std::size (table) == ChordDevice::numParameters);

int whole (float value)     { return (int) std::lround (value); }

/** By insertion, as there are never more than a handful. */
void sortNotes (std::span<int> notes)
{
    for (std::size_t i = 1; i < notes.size(); ++i)
        for (auto at = i; at > 0 && notes[at] < notes[at - 1]; --at) std::swap (notes[at], notes[at - 1]);
}
}

ChordDevice::ChordDevice()
{
    for (std::size_t i = 0; i < numParameters; ++i) values[i] = table[i].defaultValue;
}

std::span<const ParameterInfo> ChordDevice::parameters() const  { return table; }

void ChordDevice::reset()
{
    scheduler.reset();
    families.clear();
    isUpstroke = false;
}

ChordDevice::Chord ChordDevice::chordFor (int pitch, std::span<const float> settings, const keysetting::Key& key)
{
    Chord chord;
    const auto add = [&] (int p) { chord.pitches[(std::size_t) chord.size++] = p; };
    const int kind = whole (settings[type]);

    if (kind == 0)
    {
        add (pitch);
        for (std::size_t i = note1; i <= note6; ++i)
            if (const int interval = whole (settings[i]); interval != 0) add (pitch + interval);
    }
    else
    {
        auto shape = chordShapes()[(std::size_t) kind - 1];

        if (settings[inKey] > 0.5f)
        {
            // Every second note only makes chords in a scale of seven. Others say how to colour a melody, not how to harmonise it.
            const auto& scale = key.scale.size() == 7 ? key.scale : *findScale ((key.scale.notes & 0b1000) != 0 ? "minor" : "major");
            pitch = scale.nearest (pitch, key.root);
            shape = chordInScale (scale, key.root, pitch, shape.size);
        }

        for (int interval : shape.notes()) add (pitch + interval);
    }

    auto notes = std::span (chord.pitches).first ((std::size_t) chord.size);
    sortNotes (notes);

    for (int i = 0; i < std::abs (whole (settings[inversion])) && chord.size > 1; ++i)
    {
        if (settings[inversion] > 0) notes.front() += 12;
        else                         notes.back() -= 12;
        sortNotes (notes);
    }

    for (int i = 1; i < chord.size; ++i) notes[(std::size_t) i] += 12 * whole (settings[spread] * (float) i / (float) (chord.size - 1));

    sortNotes (notes);
    chord.size = (int) (std::unique (notes.begin(), notes.end()) - notes.begin());
    return chord;
}

void ChordDevice::play (const NoteEvent& e, const keysetting::Key& key)
{
    const int pressed = whole (e.pitch);
    const auto chord = chordFor (pressed, values, key);
    const int way = whole (values[direction]);
    const bool isDown = way == 1 || (way == 2 && std::exchange (isUpstroke, ! isUpstroke));
    const float slope = values[tilt] * 0.01f;

    for (int i = 0; i < chord.size; ++i)
    {
        const float place = chord.size > 1 ? (float) i / (float) (chord.size - 1) : 0.0f;                 // 0 is the first
        const float level = slope > 0 ? 1.0f - slope * (1.0f - place) : 1.0f + slope * place;
        const auto pitch = (float) chord.pitches[(std::size_t) (isDown ? chord.size - 1 - i : i)] + e.pitch - (float) pressed;
        families.start (e, pitch, e.velocity * level, (std::int64_t) std::llround (place * values[strum] * 0.001 * sampleRate));
    }
}

void ChordDevice::processNotes (Block& block, NoteOutput& output)
{
    const auto key = keysetting::keyFor (block.transport, values[follow] > 0.5f, whole (values[root]), whole (values[scale]));

    for (auto& e : block.events)
    {
        switch (e.type)
        {
            case NoteEvent::Type::on:   play (e, key); break;
            case NoteEvent::Type::off:  families.release (e); break;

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
