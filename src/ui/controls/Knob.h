#pragma once

#include "ui/controls/ValueControl.h"
#include "ui/theme/FocusShape.h"

namespace daw::ui
{
/** Draws a knob with its arc. Rows of a canvas use this without having a component each. */
void drawKnob (juce::Graphics&, juce::Rectangle<float> area, double fraction, double arcFrom, juce::Colour arc, bool isHovered, bool isEnabled = true);

class Knob final : public ValueControl, public FocusShape
{
public:
    enum class Size { small = 22, medium = 28, large = 34, huge = 50 };

    Knob (ValueSpec, Size, bool startsInMiddle = false);

    void setArcColour (juce::Colour c)      { arcColour = c; repaint(); }
    /** Movement from inside the device, such as by the synth's own LFO: a thin ring from the value to where it is taken,
        and a dot where it is now. All as fractions of the range. */
    struct Modulation { double to = 0.0; std::optional<double> now; bool operator== (const Modulation&) const = default; };
    void setModulation (std::optional<Modulation> m)    { if (std::exchange (modulation, m) != m) repaint(); }

    void paint (juce::Graphics&) override;
    Shape focusShape() const override;

private:
    Size knobSize;
    bool isBipolar;
    std::optional<Modulation> modulation;
    juce::Colour arcColour = colour::on;
};
}
