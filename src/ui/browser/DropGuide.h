#pragma once

#include "ui/browser/BrowserItem.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace daw::ui
{
/** Shows where a drag from the browser, or of files from outside, would go, and puts it there.
    It lies over the whole window, dims what isn't the target and lets the mouse through. */
class DropGuide final : public juce::Component
{
public:
    DropGuide()                         { setInterceptsMouseClicks (false, false); }

    /** For the words that say what would happen. */
    std::function<void (juce::String)> onHint;

    /** Does what was let go for: a sentence for the history, and the script. */
    std::function<bool (const juce::String& label, const juce::String& script)> onDrop;

    /** The position is within the window. */
    void move (juce::Point<int>, const BrowserItems&);
    void end();
    bool drop (juce::Point<int>, const BrowserItems&);

    void paint (juce::Graphics&) override;

private:
    std::optional<Drop> target;             // its area is within the window
    bool isDragging = false;

    std::optional<Drop> find (juce::Point<int>, const BrowserItems&) const;
};
}
