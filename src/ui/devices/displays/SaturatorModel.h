#pragma once

#include "dsp/Processor.h"
#include "ui/devices/ShownDevice.h"
#include <array>
#include <memory>
#include <span>

namespace daw::ui
{
/** A saturator of our own, which has the settings of the one that is shown and works out what its curve makes of a
    wave. What stands around the curve there, such as the automatic level, is left out, so that a wave that is pressed
    flat also looks flat. */
class SaturatorModel
{
public:
    SaturatorModel();

    void follow (const ShownDevice&);
    /** One of the curves by itself, for a picture of it. */
    void show (int curve, float driveDb);
    void process (std::span<float>);

    /** What comes out for inputs from -1 to 1, which lie as the points of half a sine do. */
    static constexpr int points = 120;
    std::array<float, points> curve();
    static float inputAt (int point);

    static constexpr float tallest = 1.35f;                 // uneven curves go past full scale on one side

private:
    std::unique_ptr<dsp::Processor> spare;
};
}
