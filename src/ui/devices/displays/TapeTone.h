#pragma once

#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** What the medium does to quiet sound at each frequency, without the wavering and the noises. */
class TapeTone final : public DeviceDisplay
{
public:
    explicit TapeTone (ShownDevice& d) : DeviceDisplay (d)      { keepLayers (0.12f); }

private:
    static constexpr float range = 18.0f;                   // dB up and down

    double gainAt (double hz) const;
    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override                        {}
};
}
