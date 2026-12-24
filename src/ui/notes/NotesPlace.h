#pragma once

#include "ui/notes/NotesState.h"

namespace daw::ui
{
/** Where a note editor looks. */
struct NotesPlace
{
    TimeAxis axis;
    double scrollY = 0.0;
};

/** What there is to see, and how much of it fits. */
struct NotesToShow
{
    const PitchRows& rows;
    const NoteList& notes;
    const notation::ChannelNotes* others = nullptr;     // all tracks of the pattern, if the others are shown too
    Ticks length = 0, end = 0, bar = 0;         // of the pattern, and where the clip stops repeating it
    Ticks step = notation::ticksPerBeat / 4;    // that has to be wide enough to hit
    int root = 60;                              // of the track's sound
    int width = 0, height = 0;
    std::optional<Ticks> at;                    // a time that was asked for
};

/** Where to look first. Sideways that is the time asked for, or else the whole pattern, or its first notes if the
    whole would be too small to write in. Up and down it is all notes if they fit, or else the middle of those in view,
    so there is always one to be seen. Without notes it is where the other tracks play, or the root of the sound. */
NotesPlace placeFor (const NotesToShow&);

/** How to look to see all of a time. Up and down as above, for these notes. */
NotesPlace placeToFit (const NotesToShow&, TimeRange, const NoteList&);

/** The whole pattern, with a little of its repeats. */
TimeRange wholeOf (const NotesToShow&);

/** How to look to bring the closest note above or below the view into it. */
NotesPlace placeBeyond (const NotesToShow&, NotesPlace now, bool above);

/** How many notes are above and below the view. */
std::pair<int, int> notesBeyond (const NotesToShow&, NotesPlace now);
}
