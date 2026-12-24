#pragma once

#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** The swing of a needle after a force: it takes 0.3 s to 99 % of the way and goes a little too far, as the meters of
    old devices do. */
class NeedleSwing
{
public:
    /** Moves on by some seconds. True while it moves by more than can be seen. */
    bool step (double seconds, double goal);
    double value() const                                { return place; }

private:
    double place = 0.0, speed = 0.0;
};

/** By how much a device turns down, on a lit meter with a needle that rests at 0 on the right. */
class NeedleMeter final : public DeviceDisplay
{
public:
    /** `whichMeter` is the place of the reduction in the device's table. */
    NeedleMeter (ShownDevice& d, std::size_t whichMeter) : DeviceDisplay (d), meter (whichMeter)      { keepLayers (0.0f); }

    void refresh() override;
    /** The light behind the scale and the word under it. */
    void setFace (juce::Colour light, const juce::String& word);
    double shown() const                                { return swing.value(); }

private:
    static constexpr float most = 20.0f;

    const std::size_t meter;
    juce::Colour light { 0xfff0e0b8 };
    juce::String name;
    NeedleSwing swing;
    double lastTime = 0.0;

    /** A meter keeps about its shape in the middle of whatever glass it gets. */
    juce::Rectangle<float> plate() const
    {
        const auto all = getLocalBounds().toFloat().reduced (7.0f);
        return all.withSizeKeepingCentre (juce::jmin (all.getWidth(), all.getHeight() * 2.1f), juce::jmin (all.getHeight(), all.getWidth() * 0.80f));
    }
    juce::Point<float> pivot() const                    { return { plate().getCentreX(), plate().getBottom() + plate().getHeight() * 0.10f }; }
    float radius() const                                { return juce::jmin (plate().getHeight() * 0.80f, plate().getWidth() * 0.58f); }
    float reach() const;                                // of the needle to each side, in radians
    float angleOf (float db) const;                     // clockwise from the top

    void drawGround (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
