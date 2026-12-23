#pragma once

#include "ui/support/Actions.h"

namespace daw::ui
{
/** A view that edits something. One pane at a time has the keyboard and receives the edit
    actions; the shell gives it focus when it is clicked. */
class Pane : public juce::Component
{
public:
    Pane()
    {
        setWantsKeyboardFocus (true);
        setMouseClickGrabsKeyboardFocus (false);
    }

    virtual bool canPerform (Action) const      { return false; }
    virtual void performAction (Action) {}

    /** Escape goes here first. Returns false when there was nothing to step back from. */
    virtual bool stepBack()                     { return false; }

    virtual void setHasFocus (bool isFocused)
    {
        if (std::exchange (hasFocus, isFocused) != isFocused) repaint (getLocalBounds().removeFromTop (focusLine));
    }

protected:
    static constexpr int focusLine = 2;
    bool hasFocus = false;
};
}
