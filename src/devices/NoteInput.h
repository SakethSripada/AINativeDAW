#pragma once

#include "dsp/Processor.h"
#include "model/NoteExpression.h"
#include <array>
#include <tracktion_engine/tracktion_engine.h>

namespace daw::devices
{
/** Turns MIDI into the note events that built-in instruments take. Audio thread. */
class NoteInput
{
public:
    static constexpr std::size_t maxEvents = 1024;     // in one block

    struct Timing
    {
        double sampleRate = 48000;
        double secondsPerBeat = 0.5;
        double offsetSeconds = 0;           // added to every message's timestamp
        int numSamples = 0;
        std::span<const int> chokes {};     // samples at which everything sounding is cut off, in order
    };

    /** Forgets held notes without producing events. */
    void reset();

    /** The result is valid until the next call. */
    std::span<const dsp::NoteEvent> read (const tracktion::engine::MidiMessageArray&, const Timing&);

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
    };

    std::array<Channel, 16> channels {};
    std::array<dsp::NoteEvent, maxEvents> events {};
    std::size_t count = 0;
    std::int32_t nextId = 1;
    bool hasOverflowed = false;

    void add (const dsp::NoteEvent&);
    void handle (const juce::MidiMessage&, int sample, const Timing&);
    void noteOn (Channel&, int pitch, float velocity, int sample);
    void release (Key&, int sample);
    void controller (Channel&, int number, int value, int sample, const Timing&);
    void allOff (int sample);
    void chokeUntil (int sample, std::span<const int>& chokes);
};
}
