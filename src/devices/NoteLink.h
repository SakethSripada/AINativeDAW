#pragma once

#include "dsp/Processor.h"
#include <bit>
#include <juce_audio_basics/juce_audio_basics.h>

/** How notes get from a note effect to the next built-in device.

    The engine passes MIDI from one device to the next, which has no room for pitches between the
    keys, bends of single notes or more than one note on a key. So each event travels as a few
    private messages that only NoteInput reads: one for each value that isn't at its default, then
    one that completes it. They are eight bytes long, because JUCE stores no more without allocating.
    Third-party plugins never see them; for those there is NoteOutlet::To::plugin. */
namespace daw::devices::notelink
{
/** Says that notes come from a note effect. Sent at least once in every block, so that whoever
    listens notices when the effect is taken away. */
juce::MidiMessage marker();

/** Calls add (const juce::MidiMessage&) for each message. */
template <typename Add>
void write (const dsp::NoteEvent&, Add&& add);

bool isLink (const juce::MidiMessage&);

/** Puts the events back together. Audio thread. */
class Reader
{
public:
    /** True when the message completes an event, which is then in the argument. */
    bool read (const juce::MidiMessage&, dsp::NoteEvent&);

private:
    dsp::NoteEvent partial;
};

//==============================================================================
/** Above 127, which no byte inside a real message can be. */
enum class Field : std::uint8_t { marker = 0x80, id, pitch, velocity, pan, slideSeconds, bend, value, type };

juce::MidiMessage message (Field, std::uint32_t bits);

template <typename Add>
void write (const dsp::NoteEvent& event, Add&& add)
{
    const dsp::NoteEvent usual;

    const auto send = [&] (Field field, auto value, auto usualValue)
    {
        if (value != usualValue) add (message (field, std::bit_cast<std::uint32_t> (value)));
    };

    send (Field::id, event.noteId, usual.noteId);
    send (Field::pitch, event.pitch, usual.pitch);
    send (Field::velocity, event.velocity, usual.velocity);
    send (Field::pan, event.pan, usual.pan);
    send (Field::slideSeconds, event.slideSeconds, usual.slideSeconds);
    send (Field::bend, event.bendSemitones, usual.bendSemitones);
    send (Field::value, event.value, usual.value);
    add (message (Field::type, (std::uint32_t) event.type));
}
}
