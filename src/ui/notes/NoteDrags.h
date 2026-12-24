#pragma once

#include "ui/notes/NotesCanvas.h"

/** What dragging does in the note editor. Each edits the pattern live and becomes one undo step. */
namespace daw::ui
{
/** Moves the selected notes, copies them if Shift was held at the press, or sets their velocity with the key that
    leaves the grid and a vertical movement. As a click it can add the note to the selection or take it out. */
std::unique_ptr<CanvasDrag> makeNoteMoveDrag (NotesCanvas&, const Note& grabbed, const juce::MouseEvent&, bool clickToggles);
std::unique_ptr<CanvasDrag> makeNoteResizeDrag (NotesCanvas&, const Note& grabbed, bool isEnd, const juce::MouseEvent&);

/** Adds a note with the press and holds it: up and down is its pitch, sideways its length. */
std::unique_ptr<CanvasDrag> makeNoteDrawDrag (NotesCanvas&, const juce::MouseEvent&);

/** Adds a note in each grid step that it crosses, all at the pitch of the press. */
std::unique_ptr<CanvasDrag> makeNotePaintDrag (NotesCanvas&, const juce::MouseEvent&);

/** Deletes each note on the pointer's way. */
std::unique_ptr<CanvasDrag> makeNoteEraseDrag (NotesCanvas&, const juce::MouseEvent&);

/** Cuts the note under the press, and those that a slanted line from there crosses. */
std::unique_ptr<CanvasDrag> makeNoteSliceDrag (NotesCanvas&, const juce::MouseEvent&);

/** Selects what it crosses, together with what is selected if Shift or Command is held. */
std::unique_ptr<CanvasDrag> makeNoteMarqueeDrag (NotesCanvas&, const juce::MouseEvent&);
}
