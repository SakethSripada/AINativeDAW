#pragma once

#include "ui/notes/NotesCanvas.h"

/** What dragging does in the note editor. Each edits the pattern live and becomes one undo step. */
namespace daw::ui
{
/** Moves the selected notes, copies them with Shift, or sets their velocity with Alt and a
    vertical movement. */
std::unique_ptr<CanvasDrag> makeNoteMoveDrag (NotesCanvas&, const Note& grabbed, const juce::MouseEvent&);
std::unique_ptr<CanvasDrag> makeNoteResizeDrag (NotesCanvas&, const Note& grabbed, bool isEnd);

/** Adds a note where the pointer went down, once it is released or dragged. */
std::unique_ptr<CanvasDrag> makeNoteDrawDrag (NotesCanvas&, const juce::MouseEvent&);
std::unique_ptr<CanvasDrag> makeNoteEraseDrag (NotesCanvas&);
std::unique_ptr<CanvasDrag> makeNoteSliceDrag (NotesCanvas&, const Note&);
std::unique_ptr<CanvasDrag> makeNoteMuteDrag (NotesCanvas&, bool mute);

/** Selects what it crosses. As a click it adds a note if nothing was selected. */
std::unique_ptr<CanvasDrag> makeNoteMarqueeDrag (NotesCanvas&, const juce::MouseEvent&, bool clickAdds);
std::unique_ptr<CanvasDrag> makeNotePanDrag (NotesCanvas&);
}
