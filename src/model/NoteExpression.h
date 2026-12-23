#pragma once

#include "notation/Notes.h"
#include <juce_audio_basics/juce_audio_basics.h>

/** Per-note slide, pan and fine pitch, carried to the built-in instruments as controllers
    that MIDI leaves undefined. Third-party instruments never receive them.

    A slide is not a note: it moves the pitch of the note that is sounding, so it has no
    note-on, and therefore no note-off that could be confused with that note's. */
namespace daw::expression
{
inline constexpr int slideLengthHigh = 102, slideLengthLow = 103;   // set these, then slideTo starts it
inline constexpr int slideTo = 104;
inline constexpr int panLeft = 105, panRight = 106;                 // these apply to the next note-on
inline constexpr int fineDown = 107, fineUp = 108;
inline constexpr int slideUnitsPerBeat = 128;

inline void addSlide (juce::MidiMessageSequence& sequence, int midiChannel, const notation::Note& note, double beat)
{
    const auto units = juce::jlimit<notation::Ticks> (0, 16383, note.length * slideUnitsPerBeat / notation::ticksPerBeat);
    sequence.addEvent (juce::MidiMessage::controllerEvent (midiChannel, slideLengthHigh, (int) units / 128), beat);
    sequence.addEvent (juce::MidiMessage::controllerEvent (midiChannel, slideLengthLow, (int) units % 128), beat);
    sequence.addEvent (juce::MidiMessage::controllerEvent (midiChannel, slideTo, note.pitch), beat);
}

inline void addPanAndFine (juce::MidiMessageSequence& sequence, int midiChannel, const notation::Note& note, double beat)
{
    sequence.addEvent (juce::MidiMessage::controllerEvent (midiChannel, note.pan < 0 ? panLeft : panRight, std::abs (note.pan)), beat);
    sequence.addEvent (juce::MidiMessage::controllerEvent (midiChannel, note.fine < 0 ? fineDown : fineUp, std::abs (note.fine)), beat);
}
}
