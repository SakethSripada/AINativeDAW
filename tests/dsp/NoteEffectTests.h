#pragma once

#include "DeviceTests.h"
#include <map>

/** Checks for devices that change notes, which the ones in DeviceTests can't see. */
namespace daw::dsp::test
{
/** How to play notes to a note effect. */
struct Playing
{
    int blockSize = 512;
    double startBeat = 0;
    std::function<double (double beat)> tempo = [] (double) { return 120.0; };
    std::function<void (Processor&, double beat)> move = {};            // automation, before every block
    bool isPlaying = true;
    int keyRoot = 0;
    std::uint16_t keyNotes = 0;
};

/** Apart from the functions of the same names in SynthTests.h, whose notes are played at full strength. */
inline namespace effects
{
inline NoteEvent on (int sample, std::int32_t id, float pitch, float velocity = 0.8f)   { return { NoteEvent::Type::on, sample, id, pitch, velocity }; }
inline NoteEvent off (int sample, std::int32_t id)                                      { return { NoteEvent::Type::off, sample, id }; }
}

/** What comes out within `numSamples` at 48 kHz, with offsets counted from the beginning. */
std::vector<NoteEvent> notesFrom (Processor&, std::span<const NoteEvent> events, int numSamples, const Playing& = {});

/** The pitches of the notes that start, in order. */
std::vector<int> pitchesOf (std::span<const NoteEvent>);
std::vector<int> startsOf (std::span<const NoteEvent>);

/** The notes that have started and not ended. */
std::map<std::int32_t, float> soundingAfter (std::span<const NoteEvent>);

/** Everything a note effect has to do whatever its settings are: end each note it starts through
    ten thousand random events with seeks, stops and moving settings, play the same in blocks of any
    size, never allocate, and pass nothing on out of order. */
void checkNoteEffect (const Factory&);
}
