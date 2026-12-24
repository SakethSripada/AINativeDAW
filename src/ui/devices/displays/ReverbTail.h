#pragma once

#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** How long the lows, the middle and the highs of a reverb take to die, as the level over time in decibels, where each
    falls in a straight line. With shimmer another line shows how much longer that stays. */
class ReverbTail final : public DeviceDisplay
{
public:
    explicit ReverbTail (ShownDevice& d) : DeviceDisplay (d)           { keepLayers (0.10f); }

    void refresh() override;

private:
    double tempo = 120.0;

    static constexpr float top = 10.0f;
    float bottom() const                                    { return (float) getHeight() - 18.0f; }
    double predelay() const;
    /** Seconds across the drawing: room for the longest, in steps. */
    double span() const;
    float xOf (double seconds) const                        { return (float) (seconds / span() * getWidth()); }

    std::vector<Handle> handles() const override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override                    {}
};
}
