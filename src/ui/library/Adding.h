#pragma once

#include "ui/support/Destination.h"
#include "ui/support/Workspace.h"

/** What follows when something was added: it is selected and its editor opens, so that nobody has to look for it. */
namespace daw::ui::adding
{
/** Runs a script as one undo step and goes to what it made, by the names that placing gives things. With `shouldStay`
    it is only selected. False if it couldn't be done, which has been said then. */
bool run (Workspace&, const juce::String& label, const juce::String& script, bool shouldStay = false);

/** Brings a place into view and selects what it names. The one way there for all that this library adds. */
void go (Workspace&, const Destination&);
}
