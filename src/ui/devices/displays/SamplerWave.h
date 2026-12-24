#pragma once

#include "ui/devices/displays/SampleView.h"

namespace daw::ui
{
/** The part of the sample that plays, and the loop in it. */
class SamplerWave final : public SampleView
{
public:
    explicit SamplerWave (ShownDevice& d) : SampleView (d)      { keepLayers (0.12f); }

private:
    static constexpr float loopBar = 15.0f;

    bool isLooped() const;
    void sampleChanged() override                               { renewShape(); }
    std::vector<Handle> handles() const override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
    void drawSample (juce::Graphics&, const SampleOutline&) override;
};
}
