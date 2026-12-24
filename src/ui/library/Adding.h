#pragma once

#include "ui/support/Workspace.h"

namespace daw::ui::adding
{
/** Runs a script as one undo step and goes to what it added, so that nobody has to look for it. With `shouldStay` that is
    only selected. False if it couldn't be done, which has been said then. */
bool run (Workspace&, const juce::String& label, const juce::String& script, bool shouldStay = false);
}
