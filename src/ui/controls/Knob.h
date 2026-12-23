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
    /** A thin ring from the value to where modulation takes it, and a dot where it is now.
        All as fractions of the range; nothing is drawn without them. */
    struct Modulation { double to = 0.0; std::optional<double> now; bool operator== (const Modulation&) const = default; };
    void setModulation (std::optional<Modulation> m)    { if (std::exchange (modulation, m) != m) repaint(); }

    void paint (juce::Graphics&) override;

private:
    Size knobSize;
    bool isBipolar;
    std::optional<Modulation> modulation;
    juce::Colour arcColour = colour::on;
};
}
