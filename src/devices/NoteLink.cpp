#include "NoteLink.h"
#include <utility>

namespace daw::devices::notelink
{
using dsp::NoteEvent;

namespace
{
constexpr std::uint8_t start = 0xf0, privateUse = 0x7d, end = 0xf7;
constexpr int length = 8;
}

juce::MidiMessage message (Field field, std::uint32_t bits)
{
    static_assert (sizeof (void*) >= length, "messages longer than a pointer are allocated");
    const std::uint8_t bytes[length] { start, privateUse, (std::uint8_t) field, (std::uint8_t) bits, (std::uint8_t) (bits >> 8),
                                       (std::uint8_t) (bits >> 16), (std::uint8_t) (bits >> 24), end };
    return { bytes, length };
}

juce::MidiMessage marker()      { return message (Field::marker, 0); }

bool isLink (const juce::MidiMessage& m)
{
    const auto* bytes = m.getRawData();
    return m.getRawDataSize() == length && bytes[0] == start && bytes[1] == privateUse && bytes[2] >= (std::uint8_t) Field::marker;
}

bool Reader::read (const juce::MidiMessage& m, NoteEvent& complete)
{
    const auto* bytes = m.getRawData();
    const auto bits = (std::uint32_t) bytes[3] | (std::uint32_t) bytes[4] << 8 | (std::uint32_t) bytes[5] << 16 | (std::uint32_t) bytes[6] << 24;

    switch ((Field) bytes[2])
    {
        case Field::marker:         partial = {}; break;
        case Field::id:             partial.noteId = std::bit_cast<std::int32_t> (bits); break;
        case Field::pitch:          partial.pitch = std::bit_cast<float> (bits); break;
        case Field::velocity:       partial.velocity = std::bit_cast<float> (bits); break;
        case Field::pan:            partial.pan = std::bit_cast<float> (bits); break;
        case Field::slideSeconds:   partial.slideSeconds = std::bit_cast<float> (bits); break;
        case Field::bend:           partial.bendSemitones = std::bit_cast<float> (bits); break;
        case Field::value:          partial.value = std::bit_cast<float> (bits); break;

        case Field::type:
            partial.type = (NoteEvent::Type) bits;
            complete = std::exchange (partial, {});
            return true;
    }

    return false;
}
}
