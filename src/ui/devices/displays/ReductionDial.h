#pragma once

#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** By how much a device turns down right now: a needle over a scale that spreads the first decibels, which is where
    one works, and the number. What is below the number stands on the same glass. */
class ReductionDial final : public DeviceDisplay
{
public:
    /** `meter` is the place of the reduction in the device's table. */
    ReductionDial (ShownDevice& d, std::size_t whichMeter) : DeviceDisplay (d), meter (whichMeter)     { keepLayers (0.08f); }

    void refresh() override;

    /** The middle of the needle and the length of the scale's radius. With `isLarge` the number is a readout with words. */
    void setScale (juce::Point<int> pivot, int radius, bool isLarge);

    double shown() const                                { return shownReduction; }

private:
    const std::size_t meter;
    juce::Point<int> pivot;
    int radius = 40;
    bool isLarge = false;
    float shownReduction = 0.0f;

    float angleOf (float db) const;                     // clockwise from the top
    void drawGround (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
