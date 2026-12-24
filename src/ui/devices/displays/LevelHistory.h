#pragma once

#include "ui/devices/ShownDevice.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
/** The last seconds of a compressor or limiter: the level that came in, and from the top how
    much was taken away. */
class LevelHistory final : public juce::Component
{
public:
    /** Meters by their place in the device's table, and how many decibels of reduction fill the height. */
    struct Meters { std::size_t reduction, input; float mostReduction = 24.0f; };

    LevelHistory (ShownDevice& d, Meters m) : device (d), meters (m)        { setOpaque (true); }

    /** Once per frame while it is showing. Stands still, and costs nothing, while nothing plays. */
    void refresh();

    /** What the number says, in decibels. */
    float reduction() const                             { return shownReduction; }

    void paint (juce::Graphics&) override;
    void resized() override                             { points.assign ((std::size_t) juce::jmax (1, getWidth() / 2), {}); next = 0; }

private:
    struct Point { float input = silent, reduction = 0.0f; };
    static constexpr float silent = -60.0f;

    ShownDevice& device;
    const Meters meters;
    std::vector<Point> points;                          // a ring with the oldest at `next`
    std::size_t next = 0;
    int quietFrames = 0;
    float shownReduction = 0.0f;
};
}
