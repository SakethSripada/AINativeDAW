#pragma once

#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
/** Says beside the pointer what a drag has come to, such as "Bar 5, 1 bar later". */
class PointerReadout final : public juce::Component
{
public:
    PointerReadout()            { setInterceptsMouseClicks (false, false); }

    void show (const juce::String& said, juce::Point<int> at)
    {
        if (said.isEmpty()) return hide();
        if (std::exchange (text, said) != said) repaint();
        setVisible (true);

        // Above and to the right of the pointer, or on its other side where there is no room.
        const auto space = getParentComponent()->getLocalBounds();
        const int width = juce::roundToInt (std::ceil (textWidth (text, TextStyle::small))) + 14;
        const int x = at.x + 14 + width <= space.getRight() ? at.x + 14 : at.x - 14 - width;
        const int y = at.y - 26 >= 0 ? at.y - 26 : at.y + 18;
        setBounds (juce::Rectangle<int> (x, y, width, 20).constrainedWithin (space));
        toFront (false);
    }

    /** Close below what it is about, and flat, so that it ends before the text of whatever comes next. */
    void showBelow (const juce::String& said, juce::Rectangle<int> subject, int rightLimit)
    {
        text = said;
        const int width = juce::roundToInt (std::ceil (textWidth (text, TextStyle::small))) + 14;
        setBounds (juce::jmin (subject.getCentreX() - width / 2, rightLimit - width), subject.getBottom() + 2, width, 14);
        setVisible (true);
        toFront (false);
    }

    void hide()                 { setVisible (false); }

    void paint (juce::Graphics& g) override
    {
        fillRounded (g, getLocalBounds().toFloat(), color::ground.withAlpha (0.92f), size::radiusItem);
        g.setColour (color::text);
        drawText (g, text, TextStyle::small, getLocalBounds(), juce::Justification::centred);
    }

private:
    juce::String text;
};
}
