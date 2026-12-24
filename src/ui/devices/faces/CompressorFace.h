#pragma once

#include "ui/devices/SidechainChoice.h"
#include "ui/devices/displays/CompressorHistory.h"
#include "ui/devices/displays/ReductionDial.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** Output over input in decibels, with points for the threshold and for where full scale comes out. */
class CompressorCurve final : public DeviceDisplay
{
public:
    explicit CompressorCurve (ShownDevice& d) : DeviceDisplay (d)       { keepLayers (0.10f); }
    void refresh() override;

private:
    static constexpr float quietest = -60.0f;
    float shownInput = quietest;

    float xOf (float db) const              { return (1.0f - db / quietest) * (float) getWidth(); }
    float yOf (float db) const              { return db / quietest * (float) getHeight(); }
    juce::Point<float> dot() const          { return { xOf (shownInput), yOf (compressedLevel (device, shownInput)) }; }

    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};

class CompressorFace final : public DeviceFace
{
public:
    explicit CompressorFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 760, 480 }; }
    int dockedWidth() const override                    { return 440; }
    void refresh() override;

private:
    CompressorHistory history { device };
    CompressorCurve curve { device };
    ReductionDial dial { device, 0 };
    ParameterChoice styleMenu { device, "style", {} };          // in the chain, where the four words have no room
    SidechainChoice sidechain { device };

    void layOut (Page, juce::Point<int>) override;
};
}
