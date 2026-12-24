#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** Horn and drum from above, turning as they do in the device, and the two microphones, which can be moved
    around the cabinet and away from it. */
class CabinetDisplay final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;
    void refresh() override;

private:
    std::array<float, 4> turning {};        // angles in turns and speeds in hertz

    juce::Point<float> center() const       { return { (float) getWidth() * 0.5f, (float) getHeight() * 0.40f }; }
    /** By its height, but only as far as there is room for the microphones at both sides. */
    float extent() const                    { return juce::jmin ((float) getHeight(), ((float) getWidth() * 0.5f - 18.0f) / 0.52f); }
    float radius() const                    { return extent() * 0.30f; }
    float nearestMicrophone() const         { return radius() + 10.0f; }
    float reachOfMicrophones() const        { return extent() * 0.22f; }
    juce::Point<float> microphone (float side) const;

    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class RotaryView final : public DeviceView
{
public:
    explicit RotaryView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 670; }
    void refresh() override;
    void resized() override;

private:
    CabinetDisplay cabinet { device };
};
}
