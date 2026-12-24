#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** The grains that one moment of the sound would leave behind: how late, how high, how long, how far to
    the side, and which play backward. The point moves the delay and the pitch. */
class GrainPicture final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

    void refresh() override;

private:
    double tempo = 120.0;

    bool isSynced() const                   { return device.isOn ("sync"); }
    double delay() const;                   // seconds
    float xOf (double seconds) const;
    double secondsAt (float x) const;
    float yOf (double semitones) const;

    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class GrainDelayView final : public DeviceView
{
public:
    explicit GrainDelayView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 640; }
    void refresh() override;
    void resized() override;

private:
    GrainPicture picture { device };
};
}
