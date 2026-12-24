#pragma once

#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** From the top how much is taken away at each frequency, now and at most, and from below how much of the sound is
    hiss, with the threshold that it has to pass. */
class DeesserCurve final : public DeviceDisplay
{
public:
    explicit DeesserCurve (ShownDevice& d) : DeviceDisplay (d)      { keepLayers (0.10f); }

    void refresh() override;
    float mostOfTones() const               { return *std::max_element (tones.begin(), tones.end()); }
    void setHasLabels (bool l)              { if (std::exchange (hasLabels, l) != l) repaint(); }

private:
    static constexpr float deepest = -26.0f;
    float shownShare = -60.0f, shownReduction = 0.0f;
    bool hasLabels = true;

    float xOf (double hz) const;
    float yOf (float db) const              { return juce::jlimit (0.0f, (float) getHeight(), 6.0f + db / deepest * ((float) getHeight() - 6.0f)); }
    std::array<float, 96> tones {};         // taken out at each frequency, for the mode that looks for them

    bool isSpectral() const;
    bool readTones();
    juce::Path pathFor (float reduction) const;
    juce::Path pathOfTones() const;

    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
