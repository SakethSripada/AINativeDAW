#pragma once

#include "dsp/devices/character/GainCell.h"
#include "ui/devices/displays/CompressorHistory.h"

namespace daw::ui
{
/** The gain cell of a character compressor as it is set now. */
dsp::GainCell::Settings cellOf (const ShownDevice&);
/** The same for the display of the last seconds. */
CompressorBehavior characterBehavior();

/** What comes out for what goes in with the chosen model, and a dot where the sound is now. */
class CharacterCurve final : public DeviceDisplay
{
public:
    explicit CharacterCurve (ShownDevice& d) : DeviceDisplay (d)        { keepLayers (0.10f); }

    void refresh() override;

private:
    static constexpr float quietest = -60.0f;
    float shownInput = quietest, shownReduction = 0.0f;

    float xOf (float db) const              { return (1.0f - db / quietest) * (float) getWidth(); }
    float yOf (float db) const              { return db / quietest * (float) getHeight(); }
    float outputFor (float input) const;    // without makeup
    juce::Point<float> dot() const          { return { xOf (shownInput), yOf (juce::jlimit (quietest, 0.0f, shownInput - shownReduction)) }; }

    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
