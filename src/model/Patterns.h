#pragma once

#include "model/Ids.h"
#include <tracktion_engine/tracktion_engine.h>

/** Patterns shared by any number of playlist placements.

    A pattern holds one lane of notes per channel. Placing it on the playlist adds
    an empty MIDI clip to each channel it uses; the clips refer to the pattern by id
    and read its notes when playback is built. Editing a pattern therefore changes
    every placement, and nothing is copied.

    Positions and lengths are in beats. Message thread only. */
namespace daw::patterns
{
namespace te = tracktion;

struct Note
{
    int pitch = 60;
    double start = 0, length = 1;
    int velocity = 100;             // 1 to 127
};

juce::ValueTree create (te::Edit&, const juce::String& name, double lengthInBeats);
juce::ValueTree find (const te::Edit&, te::EditItemID patternId);
juce::ValueTree addNote (te::Edit&, juce::ValueTree pattern, te::EditItemID channel, const Note&);
void removeNote (te::Edit&, juce::ValueTree note);
void setLength (te::Edit&, juce::ValueTree pattern, double lengthInBeats);

/** Adds the pattern to the playlist and returns the new placement's id. */
te::EditItemID place (te::Edit&, juce::ValueTree pattern, double startBeat, double lengthInBeats);

/** All clips belonging to placements of a pattern. */
juce::Array<te::MidiClip*> clipsUsing (te::Edit&, te::EditItemID patternId);

bool isPlacement (const te::MidiClip&);

/** Builds the event list for a placement clip, in beats from the start of the pattern. */
juce::MidiMessageSequence createPlaybackSequence (const te::MidiClip&);
}
