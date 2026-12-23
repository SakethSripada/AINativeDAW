#pragma once

#include "ui/theme/Text.h"
#include <cmath>

namespace daw::ui
{
/** Ten octaves across the width of a drawing, each as wide as the next. */
struct FrequencyAxis
{
    static constexpr double lowest = 20.0, highest = 20000.0;

    float width = 1.0f;

    float xOf (double hz) const         { return width * (float) (std::log (hz / lowest) / std::log (highest / lowest)); }
    double frequencyAt (float x) const  { return lowest * std::pow (highest / lowest, (double) x / width); }

    /** Vertical lines, with names at the bottom where there is room. */
    static void drawGrid (juce::Graphics& g, juce::Rectangle<int> area)
    {
        const FrequencyAxis axis { (float) area.getWidth() };

        for (int decade : { 10, 100, 1000, 10000 })
            for (int n = 1; n < 10; ++n)
            {
                const int hz = decade * n;
                if (hz <= lowest || hz >= highest) continue;
                const int x = area.getX() + juce::roundToInt (axis.xOf (hz));
                g.setColour (n == 1 ? colour::outline : colour::lineBar);
                g.fillRect (x, area.getY(), 1, area.getHeight());
            }

        g.setColour (colour::text3);
        for (int hz : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 })
            if (area.getWidth() > 400 || hz == 100 || hz == 1000 || hz == 10000)
                drawText (g, hz >= 1000 ? juce::String (hz / 1000) + "k" : juce::String (hz), TextStyle::small,
                          { area.getX() + juce::roundToInt (axis.xOf (hz)) + 4, area.getBottom() - 16, 30, 14 });
    }
};
}
