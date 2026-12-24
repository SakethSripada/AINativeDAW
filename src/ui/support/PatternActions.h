#pragma once

#include "ui/support/Actions.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** The actions of the Pattern menu, which both note editors also offer. */
class PatternActions
{
public:
    explicit PatternActions (Workspace& w) : workspace (w) {}

    bool canPerform (Action) const;
    void perform (Action, juce::Component& owner);

    /** Beats, bass lines, chords and melodies that are there already, by kind. The chosen one goes to the bar
        that has this time in it: on the selected track if it suits that, or else on a new one. */
    juce::PopupMenu readyMenu (Ticks at);
    void useReady (const std::string& name, Ticks at);

private:
    Workspace& workspace;
    void add();
    void select (int pattern);
};

/** "Used 3 times", or why the pattern can't be heard. */
juce::String usageText (const Workspace&, int pattern);
}
