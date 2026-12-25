#include "Logo.h"

namespace daw::ui
{
namespace
{
const juce::Colour cream { 0xfff3eee3 }, lime { 0xff8fc742 };

juce::Path half (const char* outline)
{
    auto path = juce::Drawable::parseSVGPath (outline);
    path.applyTransform (juce::AffineTransform::rotation (juce::degreesToRadians (-32.0f), 50.0f, 50.0f));
    return path;
}
}

void drawLogo (juce::Graphics& g, juce::Rectangle<float> area)
{
    static const auto upper = half ("M5 46.4A36 36 0 0 1 77 46.4Z"), lower = half ("M23 53.6A36 36 0 0 0 95 53.6Z");
    static const auto whole = upper.getBounds().getUnion (lower.getBounds());

    const auto place = juce::RectanglePlacement (juce::RectanglePlacement::centred).getTransformToFit (whole, area);
    g.setColour (cream);
    g.fillPath (upper, place);
    g.setColour (lime);
    g.fillPath (lower, place);
}
}
