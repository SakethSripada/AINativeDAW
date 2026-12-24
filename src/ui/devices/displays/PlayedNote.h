#pragma once

#include "DeviceDisplay.h"
#include "dsp/spectral/Fft.h"
#include "ui/devices/FrequencyAxis.h"

namespace daw::ui
{
/** What a note is made of: a copy of the instrument plays one with the present settings, and its tones are
    drawn as lines, bright for the attack and in full color for what is left a little later. */
class PlayedNote : public DeviceDisplay
{
public:
    PlayedNote (ShownDevice&, float pitch);

protected:
    /** Takes a moment, so once for every change that is seen. */
    void valuesChanged() override;
    void drawSpectrum (juce::Graphics&, juce::Rectangle<float>) const;
    /** Two cycles of what is left a little later, as high as there is room. */
    void drawWave (juce::Graphics&, juce::Rectangle<float>) const;
    void draw (juce::Graphics& g) override              { drawSpectrum (g, getLocalBounds().toFloat()); }

private:
    static constexpr int length = 8192;                 // samples in each of the two moments
    static constexpr double rate = 44100.0, laterSeconds = 0.5;

    const float pitch;
    std::unique_ptr<dsp::Processor> spare;
    dsp::Fft fft { length };
    std::vector<float> attack, later;                   // levels in dB of each bin
    std::vector<float> cycles;                          // samples of two cycles, the loudest at 1

    std::vector<float> levelsOf (const std::vector<float>& audio, std::size_t start);
};
}
