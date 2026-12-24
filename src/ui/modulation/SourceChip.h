#pragma once

#include "ui/controls/Button.h"
#include "ui/support/HeldDrag.h"

namespace daw::ui
{
/** A source of modulation that can be dragged onto any knob it can move. */
class SourceChip : public juce::Component, public HintSource
{
public:
    static constexpr int height = size::controlHeight;

    SourceChip (int id, juce::String shortName, juce::Colour);

    const int id;                           // of the source, for the owner
    const juce::String& name() const        { return label; }
    std::function<void()> onChoose;
    std::function<void()> onMenu;           // right click
    std::function<void (juce::Point<int> screenPosition)> onDrag;
    std::function<void()> onDrop;

    void setLabel (const juce::String& n)    { if (label != n) { label = n; repaint(); } }
    void setColour (juce::Colour c)         { if (std::exchange (tint, c) != c) repaint(); }
    void setChosen (bool isNow)             { if (std::exchange (isChosen, isNow) != isNow) repaint(); }
    void setCount (int n)                   { if (std::exchange (count, n) != n) repaint(); }

    /** Where the source is now, from 0 to 1, for one that shows it as a bar along the bottom. */
    void setLevel (float);

    /** The drag is off, although the button may still be held. */
    void cancelDrag()                       { drag.cancel(); }

    int idealWidth() const;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override      { repaint(); }
    void mouseExit (const juce::MouseEvent&) override       { repaint(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    juce::String label;
    juce::Colour tint;
    bool isChosen = false;
    HeldDrag drag;
    int count = 0;                          // of things it moves
    std::optional<int> level;               // in pixels

    juce::Rectangle<int> levelArea() const  { return getLocalBounds().reduced (4, 0).removeFromBottom (3).withHeight (2); }
};
}
