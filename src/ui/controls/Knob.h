#pragma once

#include "ui/controls/ValueControl.h"

namespace daw::ui
{
/** Draws a knob face with its arc. Rows of a canvas use this without having a component each. */
void drawKnob (juce::Graphics&, juce::Rectangle<float> area, double fraction, double arcFrom, juce::Colour arc, bool isHovered, bool isEnabled = true);

class Knob final : public ValueControl
{
public:
    enum class Size { small = 22, medium = 28, large = 34 };

    Knob (ValueSpec, Size, bool startsInMiddle = false);

    void setArcColour (juce::Colour c)      { arcColour = c; repaint(); }
    void paint (juce::Graphics&) override;

private:
    Size knobSize;
    bool isBipolar;
    juce::Colour arcColour = colour::on;
};
}
