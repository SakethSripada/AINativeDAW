#pragma once

#include "devices/NoteInput.h"

namespace daw::devices
{
/** Puts a device's notes back into the MIDI that goes on to the next one. Audio thread. */
class NoteOutlet
{
public:
    NoteOutlet()        { merged.reserve (4096); }

    enum class To
    {
        builtIn,        // everything a note event says; see NoteLink
        plugin          // ordinary MIDI on the first channel, without what a single channel can't say
    };

    /** Replaces the messages that the input reads and leaves the others, such as controllers that
        only a plugin knows. Events are in the order of their offsets. */
    void send (std::span<const dsp::NoteEvent>, tracktion::engine::MidiMessageArray&, const NoteInput&, const NoteInput::Timing&, To);

private:
    std::array<std::int32_t, 128> noteAtKey {};         // sent to a plugin and not ended; 0 for none
    tracktion::engine::MidiMessageArray merged;

    void add (const dsp::NoteEvent&, double time, To);
    void addPlain (const dsp::NoteEvent&, double time);
    void addMessage (const juce::MidiMessage&, double time);
};
}
