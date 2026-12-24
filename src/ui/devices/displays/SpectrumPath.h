#pragma once

#include "dsp/spectral/SpectrumAnalyzer.h"
#include "ui/devices/FrequencyAxis.h"

namespace daw::ui
{
using SpectrumLevels = std::array<float, (std::size_t) dsp::SpectrumAnalyzer::numBins>;

/** A line over the bands of a spectrum, from the left edge to the right. Bands that lie closer than a pixel give
    their highest. `y` turns a level into a place, and `last` is the one at the right edge. */
template <class Y>
juce::Path spectrumPath (const SpectrumLevels& levels, float width, float last, Y&& y)
{
    const FrequencyAxis axis { width };
    juce::Path path;
    float x = 0.0f, best = levels[0];
    path.preallocateSpace (3 * juce::roundToInt (width));
    path.startNewSubPath (0.0f, y (levels[0]));
    for (int i = 1; i < dsp::SpectrumAnalyzer::numBins; ++i)
    {
        const float next = axis.xOf (dsp::SpectrumAnalyzer::frequencyOf (i));
        if (next - x < 1.0f) { best = juce::jmax (best, levels[(std::size_t) i]); continue; }
        path.lineTo (x, y (best));
        x = next;
        best = levels[(std::size_t) i];
    }
    path.lineTo (x, y (best));
    path.lineTo (width, y (last));
    return path;
}
}
