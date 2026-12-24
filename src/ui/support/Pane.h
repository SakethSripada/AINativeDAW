#pragma once

#include "ui/support/Actions.h"
#include "ui/support/Destination.h"
#include "ui/theme/Theme.h"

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

    /** Scrolls until a place in this view can be seen, if it can't be already. */
    virtual void reveal (const Destination&) {}

    /** Escape goes here first. Returns false when there was nothing to step back from. */
    virtual bool stepBack()                     { return false; }

    virtual void setHasFocus (bool isFocused)
    {
        if (std::exchange (hasFocus, isFocused) != isFocused) repaint (getLocalBounds().removeFromTop (size::header));
    }

    /** What the pane is showing, for the row of tabs above it. */
    struct Caption { juce::Colour color; juce::String name, detail; };
    virtual std::optional<Caption> caption() const      { return {}; }
    std::function<void()> onCaptionChanged;

    /** Where the pane writes its own name, for one that is shown without a tab. The window takes it as the handle to move the view by. */
    virtual juce::Rectangle<int> titleArea() const      { return {}; }

protected:
    void captionChanged()                       { if (onCaptionChanged) onCaptionChanged(); }

    bool hasFocus = false;
};
}
