#pragma once

#include "ui/support/Workspace.h"

namespace daw::ui
{
/** Rows for the menu of a control: which knob of a MIDI controller moves it, and connecting one. */
void addKnobTo (juce::PopupMenu&, Workspace&, const AutomationKey&);
}
