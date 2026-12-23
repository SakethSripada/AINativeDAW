#include "Meter.h"
#include "ui/controls/LevelScale.h"

namespace daw::ui
{
namespace
{
constexpr double fallPerSecond = 24.0, peakHold = 1.5;

/** The meter leaves out the part of the fader's travel below -60 dB. */
float place (float db)
{
    constexpr auto floor = LevelScale::fractionOf (-60.0);
    return (float) juce::jlimit (0.0, 1.0, (LevelScale::fractionOf (db) - floor) / (1.0 - floor));
}

juce::Colour colourAt (float db)    { return db > -3.0f ? colour::meterHigh : db > -12.0f ? colour::meterMid : colour::meterLow; }
}

void Ballistics::update (float newLevel, double seconds)
{
    const auto elapsed = juce::jlimit (0.0, 0.5, seconds - lastTime);
    lastTime = seconds;
    level = juce::jmax (newLevel, level - (float) (elapsed * fallPerSecond));

    if (level >= peak)
    {
        peak = level;
        peakTime = seconds;
    }
    else if (seconds - peakTime > peakHold)
    {
        peak = juce::jmax (level, peak - (float) (elapsed * fallPerSecond));
    }

    if (level < -60.0f) level = -100.0f;
    if (peak < -60.0f) peak = -100.0f;
}

int meterPixels (float db, int length)      { return juce::roundToInt (place (db) * (float) length); }

void drawMeterBar (juce::Graphics& g, juce::Rectangle<float> area, float level, float peak, bool isVertical)
{
    g.setColour (colour::trough);
    g.fillRect (area);

    const auto fill = [&] (float from, float to, juce::Colour c)
    {
        const auto length = isVertical ? area.getHeight() : area.getWidth();
        const auto a = std::round (from * length), b = std::round (to * length);
        if (b <= a) return;
        g.setColour (c);
        g.fillRect (isVertical ? area.withTop (area.getBottom() - b).withHeight (b - a) : area.withX (area.getX() + a).withWidth (b - a));
    };

    fill (0.0f, place (juce::jmin (level, -12.0f)), colour::meterLow);
    if (level > -12.0f) fill (place (-12.0f), place (juce::jmin (level, -3.0f)), colour::meterMid);
    if (level > -3.0f)  fill (place (-3.0f), place (level), colour::meterHigh);

    if (peak > -60.0f)
    {
        const auto length = isVertical ? area.getHeight() : area.getWidth();
        const auto line = 1.0f / juce::jmax (1.0f, length);
        fill (juce::jmax (0.0f, place (peak) - line), juce::jmax (line, place (peak)), colourAt (peak));
    }
}
}
