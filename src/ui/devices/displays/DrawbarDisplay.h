#pragma once

#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** The nine drawbars of an organ, which are pulled down to make their overtone louder. */
class DrawbarDisplay final : public DeviceDisplay
{
public:
    explicit DrawbarDisplay (ShownDevice&);

    static constexpr int numBars = 9;
    static std::string idOf (int bar)       { return "drawbar" + std::to_string (bar + 1); }
    /** The part that is taken hold of. */
    juce::Rectangle<float> gripOf (int bar) const;

private:
    static constexpr float slotTop = 34.0f, wordsHeight = 20.0f;
    float cellWidth() const                 { return ((float) getWidth() - 16.0f) / (float) numBars; }
    float gripHeight() const                { return juce::jlimit (22.0f, 30.0f, (float) getHeight() * 0.13f); }
    float travel() const                    { return (float) getHeight() - slotTop - gripHeight() - wordsHeight - 6.0f; }

    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
