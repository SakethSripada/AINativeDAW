#pragma once

#include "ui/library/LibraryItem.h"
#include "ui/support/Workspace.h"

namespace daw::ui::adding
{
/** Where to go once something was added: to it, so that nobody has to look for it, or nowhere, so that it is only selected.
    From the mixer, which stays in view, the first device that was added opens in its window. */
enum class Then { go, stay, openWindow };

/** Runs a script as one undo step. False if it couldn't be done, which has been said then. */
bool run (Workspace&, const juce::String& label, const juce::String& script, Then = Then::go);
bool run (Workspace&, const Drop&);
}
