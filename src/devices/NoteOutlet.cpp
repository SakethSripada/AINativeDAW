#include "NoteOutlet.h"

namespace daw::devices
{
using dsp::NoteEvent;
using juce::MidiMessage;

namespace
{
constexpr int channel = 1;

/** What a plugin expects of a pitch wheel unless told otherwise. */
constexpr float pluginBendRange = 2;

int toSevenBits (float x)       { return juce::jlimit (0, 127, juce::roundToInt (x * 127.0f)); }
}

void NoteOutlet::send (std::span<const NoteEvent> events, tracktion::engine::MidiMessageArray& midi, const NoteInput& input,
                       const NoteInput::Timing& timing, To to)
{
    merged.clear();
    merged.isAllNotesOff = midi.isAllNotesOff;
    if (to == To::builtIn) addMessage (notelink::marker(), -timing.offsetSeconds);

    const auto timeOf = [&] (const NoteEvent& e) { return e.sampleOffset / timing.sampleRate - timing.offsetSeconds; };
    auto next = events.begin();

    for (auto& message : midi)
    {
        if (input.isRead (message)) continue;
        for (; next != events.end() && timeOf (*next) <= message.getTimeStamp(); ++next) add (*next, timeOf (*next), to);
        merged.add (message);
    }

    for (; next != events.end(); ++next) add (*next, timeOf (*next), to);

    // Not swapped, or this would end up with an array that has less room.
    midi.clear();
    midi.isAllNotesOff = merged.isAllNotesOff;
    for (auto& message : merged) midi.add (message);
}

void NoteOutlet::add (const NoteEvent& event, double time, To to)
{
    if (to == To::builtIn) notelink::write (event, [&] (const MidiMessage& m) { addMessage (m, time); });
    else                   addPlain (event, time);
}

void NoteOutlet::addMessage (const MidiMessage& message, double time)       { merged.addMidiMessage (message, time, {}); }

void NoteOutlet::addPlain (const NoteEvent& event, double time)
{
    const auto end = [&] (std::size_t key, float velocity)
    {
        if (std::exchange (noteAtKey[key], 0) != 0) addMessage (MidiMessage::noteOff (channel, (int) key, velocity), time);
    };

    const auto keyOfNote = [&] { return (std::size_t) (std::find (noteAtKey.begin(), noteAtKey.end(), event.noteId) - noteAtKey.begin()); };

    switch (event.type)
    {
        case NoteEvent::Type::on:
        {
            const int key = juce::jlimit (0, 127, juce::roundToInt (event.pitch));
            end ((std::size_t) key, 0.5f);
            addMessage (MidiMessage::noteOn (channel, key, (juce::uint8) std::max (1, toSevenBits (event.velocity))), time);
            noteAtKey[(std::size_t) key] = event.noteId;
            break;
        }

        case NoteEvent::Type::off:
            if (const auto key = keyOfNote(); key < noteAtKey.size()) end (key, event.velocity);
            break;

        case NoteEvent::Type::allOff:
            for (std::size_t key = 0; key < noteAtKey.size(); ++key) end (key, 0.5f);
            break;

        case NoteEvent::Type::pitchBend:
            addMessage (MidiMessage::pitchWheel (channel, juce::jlimit (0, 16383, 8192 + juce::roundToInt (event.bendSemitones / pluginBendRange * 8192.0f))), time);
            break;

        case NoteEvent::Type::pressure:
            if (const auto key = keyOfNote(); key < noteAtKey.size()) addMessage (MidiMessage::aftertouchChange (channel, (int) key, toSevenBits (event.value)), time);
            break;

        case NoteEvent::Type::channelPressure:  addMessage (MidiMessage::channelPressureChange (channel, toSevenBits (event.value)), time); break;
        case NoteEvent::Type::wheel:            addMessage (MidiMessage::controllerEvent (channel, 1, toSevenBits (event.value)), time); break;

        // They would move every note on the channel.
        case NoteEvent::Type::slide:
        case NoteEvent::Type::noteBend:
        case NoteEvent::Type::timbre:
            break;
    }
}
}
