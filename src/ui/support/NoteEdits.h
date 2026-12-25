#pragma once

#include "notation/Notes.h"
#include "ui/support/Selection.h"
#include <span>

namespace daw::ui
{
using notation::Note;
using NoteList = std::vector<Note>;

/** Changes to a list of notes, worked out without the project so that they can be tested.
    Each returns the new list; the caller hands it to a command. */
namespace edits
{
/** Keeps the list sorted, and at most one note at a start and pitch: later ones in the list
    win, so notes that were dropped onto others replace them. */
NoteList tidy (NoteList);

/** Splits a list into the notes with these keys and the others. */
struct Parts { NoteList chosen, others; };
Parts take (const NoteList&, std::span<const NoteKey>);

/** Puts changed notes back among the others. */
NoteList join (Parts);

/** Moves notes together, by as much as keeps all of them in range and starting inside the pattern: at the last grid
    step at most, so that something of each can be heard. Returns by how much of the time that was. */
Ticks move (NoteList& chosen, Ticks by, int semitones, Ticks patternLength, Ticks grid);

/** Moves the ends (or the starts) of notes, leaving each at least this long. */
void resize (NoteList& chosen, Ticks by, bool isEnd, Ticks shortest, Ticks patternLength);

void quantize (NoteList& chosen, Ticks grid, Ticks patternLength);

/** Makes notes slides, or notes again. A slide bends what sounds at its start and is silent by itself, so the note before
    it is held until it ends, and is as long as before when the slide is taken away. Returns how many had nothing to bend. */
int setSlide (NoteList& all, std::span<const NoteKey>, bool shouldSlide);

/** The pitches from which a slide bends what sounds at its start. */
std::vector<int> bentBy (const NoteList&, const Note& slide);

/** Where a note is cut that was hit at a time: the closest grid line inside it, or without one exactly there. */
Ticks cutPlace (const Note&, Ticks at, Ticks grid);

/** Cuts the note with this key in two. */
void cut (NoteList&, const NoteKey&, Ticks at);

/** Whether a note of this pitch sounds during a step already, so that painting leaves the step alone. */
bool isTaken (const NoteList&, int pitch, Ticks step, Ticks length);

/** The notes of a pattern when it is longer and sounds as if the shorter one repeated. */
NoteList repeated (const NoteList&, Ticks length, Ticks longer);

/** The length that a pattern gets so that a time after its end is in it: doubled until it is, or as long as
    the clip that repeats it if that comes first. */
Ticks lengthToReach (Ticks at, Ticks length, Ticks clipLength);

std::vector<NoteKey> keysOf (const NoteList&, int pattern, int channel);
}

//==============================================================================
/** The notes of one step of the step sequencer. */
struct StepCell
{
    int count = 0;                  // more than one is a roll
    int velocity = 0;               // of the loudest
    bool mute = false;
};

/** One row of the step sequencer: the notes of a track seen as steps. */
namespace steps
{
/** The step that a note belongs to. A note slightly before a step counts as that step. */
int indexOf (Ticks start, Ticks step);

std::vector<StepCell> cells (const NoteList&, Ticks step, Ticks patternLength);

/** Whether the row is a melody, which steps can't show. */
bool isMelodic (const NoteList&);

/** The notes of one drum of a kit, and the whole list with others in their place. Without a pitch it is all of them. */
NoteList atPitch (const NoteList&, std::optional<int> pitch);
NoteList withPitch (const NoteList& all, std::optional<int> pitch, NoteList changed);

NoteList with (NoteList, int index, Ticks step, int pitch, int velocity);
NoteList without (NoteList, int index, Ticks step);
NoteList withVelocity (NoteList, int index, Ticks step, int velocity);

/** Replaces what is in a step by this many equal notes. */
NoteList withRepeats (NoteList, int index, Ticks step, int count);
int nextRepeat (int count);                                     // 1, 2, 3, 4, 6, 8, then 1

NoteList filled (int every, Ticks step, Ticks patternLength, int pitch, int velocity);
NoteList rotated (NoteList, Ticks by, Ticks patternLength);
}
}
