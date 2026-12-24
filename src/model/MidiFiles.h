#pragma once

#include "model/Project.h"
#include "notation/Notes.h"

/** Standard MIDI files: notes, tempo, meter and names, as other programs write and read them.

    What only this application knows stays out: slides, fine tuning, the pan and chance of single
    notes. A note with a chance is in the file if it plays. */
namespace daw::midifiles
{
using notation::Ticks;

struct Track
{
    std::string name;
    std::vector<notation::Note> notes;
};

struct TempoChange { Ticks at = 0; double beatsPerMinute = 120; };
struct MeterChange { Ticks at = 0; int top = 4, bottom = 4; };

struct Content
{
    std::vector<Track> tracks;                  // only those with notes
    std::vector<TempoChange> tempos;            // empty if the file doesn't say; otherwise the first is at 0
    std::vector<MeterChange> meters;
    Ticks length = 0;                           // to the end of the last note
};

bool isMidiFile (const juce::File&);

/** Notes on several channels of one track become a track each. */
Result<Content> read (const juce::File&);
Status write (const juce::File&, const Content&);

/** The whole song. With `isPlayed`, notes are where swing and grooves put them. */
Content contentOf (const Project&, bool isPlayed);

/** One pattern from its start, on its own, with the tempo and meter that the song has at a time. */
Content contentOf (const Project&, const juce::ValueTree& pattern, Ticks where);
}
