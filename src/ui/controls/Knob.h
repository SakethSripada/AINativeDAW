#pragma once

#include "ui/controls/ValueControl.h"
#include "ui/theme/FocusShape.h"
#include "ui/theme/KnobCap.h"

namespace daw::ui
{
/** Draws a knob with its arc. Rows of a canvas use this without having a component each. */
void drawKnob (juce::Graphics&, juce::Rectangle<float> area, double fraction, double arcFrom, juce::Colour arc, bool isHovered, bool isEnabled = true, Cap = Cap::slate);

class Knob final : public ValueControl, public FocusShape
{
public:
    /** Diameters over the arc. A strip of the mixer and a bar have small ones, a device's full page normal ones and
        its docked panel medium ones. A page has large ones for what matters, and one hero at most. */
    enum class Size { strip = 22, bar = 28, normal = 34, medium = 42, large = 58, hero = 88 };

    Knob (ValueSpec, Size, bool startsInMiddle = false);

    using juce::Component::setSize;
    /** A page of a device can show the same setting larger than another does. */
    void setFaceSize (Size s)                 { if (std::exchange (knobSize, s) != s) repaint(); }
    void setArcColor (juce::Colour c)       { arcColor = c; repaint(); }
    void setCap (Cap c)                     { cap = c; repaint(); }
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
    juce::Colour arcColor = color::on;
    Cap cap = Cap::slate;
};
}
