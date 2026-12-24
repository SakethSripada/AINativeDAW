#pragma once

#include "devices/NoteLink.h"
#include "model/NoteExpression.h"
#include <array>
#include <tracktion_engine/tracktion_engine.h>

namespace daw::devices
{
/** Turns MIDI into the note events that built-in instruments and note effects take. Audio thread.

    Keyboards that sense each finger (MPE) give every note a channel of its own, from the second
    one up, and send what concerns all notes on the first. Most say so with a standard message
    when they are plugged in; for the others there is Keyboard. */
class NoteInput
{
public:
    NoteInput()                             { setNoteChannels (0); }

    static constexpr std::size_t maxEvents = 1024;     // in one block

    struct Timing
    {
        double sampleRate = 48000;
        double secondsPerBeat = 0.5;
        double offsetSeconds = 0;           // added to every message's timestamp
        int numSamples = 0;
        std::span<const int> chokes {};     // samples at which everything sounding is cut off, in order
        int longestBlock = 0;               // how long a note effect may be silent before it counts as gone
    };

    /** What the user says about the keyboard. What the keyboard says itself comes on top. */
    struct Keyboard
    {
        bool sensesFingers = false;
        float bendRange = 2;                // semitones, of the pitch wheel

        bool operator== (const Keyboard&) const = default;
    };

    void setKeyboard (const Keyboard&);

    /** Forgets held notes without producing events, but not what the keyboard said about itself. */
    void reset();

    /** The result is valid until the next call. */
    std::span<const dsp::NoteEvent> read (const tracktion::engine::MidiMessageArray&, const Timing&);

    /** True if this kind of message ends up in the events. */
    bool isRead (const juce::MidiMessage&) const;

    /** True while the notes come from a note effect. */
    bool isLinked() const                   { return linked; }

private:
    struct Key
    {
        std::int32_t noteId = 0;            // 0 when silent
        std::uint8_t presses = 0;           // overlapping notes at one pitch end with the last note-off
        bool isSustained = false;           // released, but held by the pedal
    };

    struct Channel
    {
        std::array<Key, 128> keys {};
        std::int32_t lastNoteId = 0;        // the one a slide moves
        int lastPitch = -1;
        int slideHigh = 0, slideLow = 0, pan = 0, fine = 0;
        bool isPedalDown = false;
        float bend = 0, pressure = 0, timbre = 0;       // of the channel's own notes, when it has any
    };

    struct LinkedNote
    {
        std::int32_t sentId = 0, noteId = 0;
    };

    std::array<Channel, 16> channels {};
    std::array<dsp::NoteEvent, maxEvents> events {};
    std::size_t count = 0;
    std::int32_t nextId = 1;
    bool hasOverflowed = false;

    Keyboard keyboard;
    int numNoteChannels = 0;                // from the second channel up; 0 for an ordinary keyboard
    std::array<float, 16> bendRanges {};     // semitones, of each channel's wheel
    juce::MidiRPNDetector registeredParameters;

    notelink::Reader link;
    std::array<LinkedNote, 256> linkedNotes {};
    std::size_t numLinked = 0;
    bool linked = false;
    int samplesSinceMarker = 0;

    bool hasOwnNotes (std::size_t channel) const        { return channel >= 1 && (int) channel <= numNoteChannels; }
    std::int32_t takeId();
    void add (const dsp::NoteEvent&);
    void addForEachKey (Channel&, dsp::NoteEvent);
    void handle (const juce::MidiMessage&, int sample, const Timing&);
    void handleLink (const juce::MidiMessage&, int sample);
    void handleLinked (dsp::NoteEvent);
    void noteOn (std::size_t channel, int pitch, float velocity, int sample);
    void release (Key&, int sample, float velocity = 0.5f);
    void controller (std::size_t channel, int number, int value, int sample, const Timing&);
    void registeredParameter (const juce::MidiRPNMessage&, int sample);
    void setNoteChannels (int number);
    void allOff (int sample);
    void chokeUntil (int sample, std::span<const int>& chokes);
};
}
