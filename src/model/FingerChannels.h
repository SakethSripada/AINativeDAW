#pragma once

#include "notation/Notes.h"
#include <juce_audio_basics/juce_audio_basics.h>

namespace daw
{
/** Plays notes for a plugin that listens to each finger of a keyboard (MPE, lower zone): every note
    gets a MIDI channel of its own, so that its slides, fine tuning and pan move no other note. */
class FingerChannels
{
public:
    /** Notes that are played, in the order of their starts, with their times in beats. */
    struct Played { notation::Note note; double start = 0, end = 0; int velocity = 100; };

    static void addTo (juce::MidiMessageSequence&, const std::vector<Played>&);

    static constexpr int bendRange = 48;                // semitones, which is what plugins expect
    static constexpr int firstChannel = 2, lastChannel = 16;
};
}
