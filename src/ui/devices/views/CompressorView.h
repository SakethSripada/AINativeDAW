#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/SidechainChoice.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/LevelHistory.h"

namespace daw::ui
{
/** What comes out for what goes in, with a dot where the sound is now. */
class CompressorCurve final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

    void refresh() override;

private:
    static constexpr float quietest = -60.0f;
    float shownInput = quietest, shownReduction = 0.0f;

    float xOf (float db) const              { return (1.0f - db / quietest) * (float) getWidth(); }
    float yOf (float db) const              { return db / quietest * (float) getHeight(); }
    float outputFor (float input) const;    // without makeup

    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
    juce::Colour handleColour() const override              { return colour::on; }
    juce::Point<float> dot() const          { return { xOf (shownInput), yOf (juce::jlimit (quietest, 0.0f, shownInput + shownReduction)) }; }
};

class CompressorView final : public DeviceView
{
public:
    explicit CompressorView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 770; }
    void refresh() override;
    void resized() override;

private:
    CompressorCurve curve { device };
    LevelHistory history { device, { 0, 1 } };
    SidechainChoice sidechain { device };
};
}
