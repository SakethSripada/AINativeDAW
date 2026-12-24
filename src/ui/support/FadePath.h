#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace daw::ui
{
namespace te = tracktion;

/** The curve of a fade from where it is silent to where it has its full level. */
inline juce::Path fadePath (te::AudioFadeCurve::Type type, juce::Point<float> silent, juce::Point<float> full)
{
    juce::Path path;
    path.startNewSubPath (silent);
    const int parts = type == te::AudioFadeCurve::linear ? 1 : 32;

    for (int i = 1; i <= parts; ++i)
    {
        const float alpha = (float) i / (float) parts;
        path.lineTo (silent.x + (full.x - silent.x) * alpha, silent.y + (full.y - silent.y) * te::AudioFadeCurve::alphaToGainForType (type, alpha));
    }

    return path;
}
}
