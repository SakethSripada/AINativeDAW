#pragma once

#include "ui/notes/NotesState.h"
#include "ui/support/Actions.h"
#include "ui/support/NoteEdits.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** The edit actions as they apply to the selected notes. Quantise and the tools take all of them
    if none is selected. */
class NoteActions
{
public:
    NoteActions (Workspace& w, NotesState& s) : workspace (w), state (s) {}

    bool canPerform (Action) const;
    void perform (Action);

    /** Strum, flam, chop and so on, for the selected notes, or for all of them if none is. */
    juce::PopupMenu toolsMenu();

private:
    Workspace& workspace;
    NotesState& state;
    NoteList clipboard;                 // from the start of the bar that the first one was in

    const PatternItem* pattern() const      { return workspace.scene.pattern (workspace.selection.pattern()); }
    const NoteList& notes() const;
    std::vector<NoteKey> selected() const   { return workspace.selection.notesIn (workspace.selection.pattern(), state.channel); }

    /** Changes the selected notes, leaves the others, and selects the result. */
    void change (const juce::String& label, const std::function<void (NoteList&)>&);
    void add (const juce::String& label, NoteList);
    void paste();
};
}
