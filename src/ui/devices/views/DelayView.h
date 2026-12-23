#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** When the echoes come and how loud they are: left above the middle, right below. */
class Echoes final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

    void refresh() override;

private:
    double tempo = 120.0;

    double secondsOf (bool isRight) const;
    double span() const;                    // seconds across the drawing

    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class DelayView final : public DeviceView
{
public:
    explicit DelayView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 778; }
    void refresh() override;
    void resized() override;

private:
    Echoes echoes { device };
};
}
