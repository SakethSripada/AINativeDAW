#pragma once

#include "notation/Time.h"
#include <map>
#include <span>
#include <vector>

/** The text form of notes, used by scripts and AI agents.

        Kick: 1 2.75 | 1 2.5
        Hat(v90): 1..4.5/.5 | 1..3.5/.5 4:1v110-50*8
        F#1@1:2.5 >A1@2.5:.5 | {F#m9}@1:4

    A line belongs to one lane and "|" starts its next bar. Beats count from 1 in each
    bar. Printing then parsing gives back exactly the same notes. */
namespace daw::notation
{
struct Note
{
    Ticks start = 0;                // from the beginning of the pattern
    int pitch = 60;
    Ticks length = ticksPerBeat / 4;
    int velocity = 100;             // 1 to 127
    bool slide = false;             // bends the notes sounding at its start to its pitch
    int chance = 100;               // percent
    bool mute = false;
    int pan = 0;                    // -100 to 100
    int fine = 0;                   // cents
    int release = 64;

    auto operator<=> (const Note&) const = default;
};

/** Something a line can be headed with: a channel, or one pad of a drum instrument. */
struct Lane
{
    std::string name;
    int channel = 0;                // the caller's index, returned with the notes
    int pitch = 60;                 // for events that give none
    bool isPad = false;             // shares its channel with others, and only notes at its pitch are its own
};

struct NotesContext
{
    std::span<const Lane> lanes {};
    int defaultChannel = 0;         // for lines without a lane name
    int defaultPitch = -1;          // for events without a pitch on such lines; -1 makes that an error
    Ticks ticksPerBar = 4 * ticksPerBeat;
};

using ChannelNotes = std::map<int, std::vector<Note>>;

/** Lanes that are named but empty ("Kick: -") appear with no notes. */
Result<ChannelNotes> parseNotes (std::string_view, const NotesContext&);

/** The number of bars written, counting empty ones, e.g. 2 for "1 3 | -". */
int countBars (std::string_view);

std::string printNotes (const ChannelNotes&, const NotesContext&);
}
