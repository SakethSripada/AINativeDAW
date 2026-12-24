#pragma once

#include "dsp/devices/harmony/HarmonyParameters.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** The singers on a stage, seen from the front: left and right as they are heard, and higher up the
    louder they are, each with the note that it sings. Each voice can be dragged. */
class HarmonyStage final : public DeviceDisplay
{
public:
    explicit HarmonyStage (ShownDevice& d) : DeviceDisplay (d)      { keepLayers (0.16f); pitches.fill (-1.0f); }

    void refresh() override;

private:
    std::array<float, dsp::harmony::numVoices + 1> pitches; // of the singer and each voice, below zero in a pause

    juce::Point<float> placeOf (double pan, double level) const;
    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
    void drawSinger (juce::Graphics&, juce::Point<float> at, const juce::String& name, juce::Colour, float pitch) const;
};
}
