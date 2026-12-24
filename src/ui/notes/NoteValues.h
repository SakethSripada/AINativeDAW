#pragma once

#include "ui/notes/NotesState.h"

namespace daw::ui
{
/** Opens a small panel beside a note with its velocity, chance, pan and fine tuning. The other selected notes
    change by as much as this one does. */
void showNoteValues (Workspace&, const ShownNotes&, const Note&, juce::Component& grid, juce::Rectangle<int> area);
}
