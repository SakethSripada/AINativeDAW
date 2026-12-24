#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** How the tail fades: the middle filled, lows, highs and what shimmer adds as lines of their own. */
class ReverbTail final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

    void refresh() override;

private:
    double tempo = 120.0;

    double predelay() const;                // seconds
    double span() const;                    // seconds across the drawing
    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class ReverbView final : public DeviceView
{
public:
    explicit ReverbView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 896; }
    void refresh() override;
    void resized() override;

private:
    ReverbTail tail { device };
};
}
