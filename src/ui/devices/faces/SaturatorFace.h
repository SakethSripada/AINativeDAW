#pragma once

#include "ui/devices/displays/HeatedWave.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** The wave as it glows under the drive, and the eight curves that can press it. */
class SaturatorFace final : public DeviceFace
{
public:
    explicit SaturatorFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 760, 480 }; }
    int dockedWidth() const override                    { return 440; }
    bool isOnSimplePage (std::string_view id, const std::vector<std::string>& shown) const override;
    void refresh() override;

private:
    HeatedWave wave { device };
    SaturatorCurve curve { device };
    ParameterSegments curves { device, "curve", {} };   // on the full page
    ParameterChoice curveMenu { device, "curve", {} };  // in the chain

    void layOut (Page, juce::Point<int> size) override;
};
}
