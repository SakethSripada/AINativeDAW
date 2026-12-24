#pragma once

#include "ui/theme/Surface.h"

namespace daw::ui
{
/** What comes in from a microphone, as a bar that rises at once and falls slowly, and a word for it. */
class InputLevel
{
public:
    static constexpr float silence = -60.0f, heard = -40.0f, tooLoud = -1.0f;       // decibels

    /** Both return true if the bar has to be drawn again. */
    bool rise (float gain)
    {
        const float now = std::max (level, juce::Decibels::gainToDecibels (gain, silence));
        return std::exchange (level, now) != now;
    }

    bool fall (float seconds)
    {
        const float now = std::max (silence, level - seconds * 40.0f);
        return std::exchange (level, now) != now;
    }

    bool isHeard() const                { return level > heard; }
    bool isTooLoud() const              { return level > tooLoud; }
    juce::String word() const           { return isTooLoud() ? "Too loud" : isHeard() ? "Signal" : ""; }

    void paint (juce::Graphics& g, juce::Rectangle<int> area) const
    {
        const float radius = (float) area.getHeight() / 2.0f;
        fillRounded (g, area.toFloat(), color::deep, radius);
        if (level <= silence) return;
        const float width = juce::jmax (2.0f * radius, (float) area.getWidth() * (1.0f - level / silence));
        fillRounded (g, area.toFloat().withWidth (width), isTooLoud() ? color::meterHigh : level > -9.0f ? color::meterMid : color::meterLow, radius);
    }

private:
    float level = silence;
};
}
