#pragma once

#include "ui/controls/Button.h"

namespace daw::ui
{
/** Stands before the velocity lane, at its top edge. A click opens or folds the lane, a drag sets its height. */
class VelocityHeader final : public juce::Component, public HintSource
{
public:
    std::function<void()> onClick;
    std::function<int()> heightNow;
    std::function<void (int)> onHeight;

    VelocityHeader()
    {
        setTitle ("Velocity lane");
        setOpaque (true);
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    }

    void setOpen (bool o)                                       { if (std::exchange (isOpen, o) != o) repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto tone = isMouseOverOrDragging() ? color::text : color::text2;
        g.fillAll (color::panel);
        g.setColour (tone);
        drawIcon (g, isOpen ? Icon::chevronDown : Icon::chevronRight, juce::Rectangle<float> (2.0f, 0.0f, 12.0f, 20.0f), 10.0f);
        drawText (g, "Velocity", TextStyle::small, { 15, 0, getWidth() - 15, 20 });
    }

    void mouseEnter (const juce::MouseEvent&) override          { repaint(); }
    void mouseExit (const juce::MouseEvent&) override           { repaint(); }
    void mouseDown (const juce::MouseEvent&) override           { before = heightNow(); }
    void mouseDrag (const juce::MouseEvent& e) override         { if (! e.mouseWasClicked()) onHeight (before - e.getDistanceFromDragStartY()); }
    void mouseUp (const juce::MouseEvent& e) override           { if (e.mouseWasClicked()) onClick(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override { return { "Velocity", { { "Click", isOpen ? "Fold" : "Open" }, { "Drag", "Height" } } }; }

private:
    bool isOpen = true;
    int before = 0;
};
}
