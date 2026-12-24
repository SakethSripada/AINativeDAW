#include "MusicSigns.h"
#include <algorithm>
#include <array>

namespace daw::ui::musicSigns
{
namespace
{
constexpr juce::juce_wchar sharp = 0x266f, flat = 0x266d, natural = 0x266e;
constexpr std::array<std::pair<juce::juce_wchar, juce::juce_wchar>, 3> standIns {{ { sharp, 0x2021 }, { flat, 0x2020 }, { natural, 0x00b6 } }};

/** In units of the font's size, centered on x = 0 with the base line at y = 0. */
juce::Path shapeOf (juce::juce_wchar sign, float weight)
{
    const float stem = weight > 500.0f ? 0.085f : 0.065f, bar = weight > 500.0f ? 0.115f : 0.09f;
    juce::Path shape;
    const auto line = [&] (float x1, float y1, float x2, float y2, float width) { shape.addLineSegment ({ x1, y1, x2, y2 }, width); };

    if (sign == sharp)
    {
        line (-0.085f, -0.70f, -0.085f, 0.05f, stem);
        line (0.085f, -0.75f, 0.085f, 0.0f, stem);
        line (-0.20f, -0.44f, 0.20f, -0.53f, bar);
        line (-0.20f, -0.17f, 0.20f, -0.26f, bar);
    }
    else if (sign == natural)
    {
        line (-0.10f, -0.75f, -0.10f, -0.14f, stem);
        line (0.10f, -0.56f, 0.10f, 0.05f, stem);
        line (-0.10f, -0.45f, 0.10f, -0.51f, bar);
        line (-0.10f, -0.19f, 0.10f, -0.25f, bar);
    }
    else
    {
        juce::Path bowl;
        bowl.startNewSubPath (-0.12f, -0.38f);
        bowl.cubicTo (0.02f, -0.50f, 0.17f, -0.44f, 0.15f, -0.29f);
        bowl.cubicTo (0.13f, -0.17f, 0.0f, -0.08f, -0.12f, -0.02f);
        juce::PathStrokeType (bar * 0.9f).createStrokedPath (shape, bowl);
        line (-0.13f, -0.76f, -0.13f, 0.02f, stem);
    }

    return shape;
}
}

juce::String withStandIns (const juce::String& text)
{
    if (! text.containsAnyOf (juce::String (juce::CharPointer_UTF8 ("\xe2\x99\xad\xe2\x99\xae\xe2\x99\xaf")))) return text;
    auto result = text;
    for (const auto& [sign, standIn] : standIns) result = result.replaceCharacter (sign, standIn);
    return result;
}

juce::Path extractFrom (juce::GlyphArrangement& glyphs, float size, float weight)
{
    juce::Path signs;

    for (int i = glyphs.getNumGlyphs(); --i >= 0;)
    {
        const auto& glyph = glyphs.getGlyph (i);
        const auto found = std::ranges::find (standIns, glyph.getCharacter(), &std::pair<juce::juce_wchar, juce::juce_wchar>::second);
        if (found == standIns.end()) continue;
        signs.addPath (shapeOf (found->first, weight), juce::AffineTransform::scale (size).translated ((glyph.getLeft() + glyph.getRight()) / 2.0f, glyph.getBaselineY()));
        glyphs.removeRangeOfGlyphs (i, 1);
    }

    return signs;
}
}
