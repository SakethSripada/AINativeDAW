#include "UiFixture.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Kinds.h"
#include "ui/theme/TrackColors.h"
#include <catch2/catch_test_macros.hpp>
#include <set>

using namespace daw;
using namespace daw::ui;

namespace
{
juce::String utf8 (const char* text)       { return juce::String (juce::CharPointer_UTF8 (text)); }

juce::Image pictureOf (int width, int height, const std::function<void (juce::Graphics&)>& draw)
{
    juce::Image image (juce::Image::ARGB, width, height, true, juce::SoftwareImageType());
    juce::Graphics g (image);
    draw (g);
    return image;
}

/** The smallest rectangle around everything that was drawn. */
juce::Rectangle<int> inkOf (const juce::Image& image)
{
    juce::Rectangle<int> ink;
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
            if (image.getPixelAt (x, y).getAlpha() > 40) ink = ink.isEmpty() ? juce::Rectangle<int> (x, y, 1, 1) : ink.getUnion ({ x, y, 1, 1 });
    return ink;
}

bool isSame (const juce::Image& a, const juce::Image& b)
{
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
            if (a.getPixelAt (x, y) != b.getPixelAt (x, y)) return false;
    return true;
}
}

TEST_CASE ("icons stay inside of their grid", "[ui][look]")
{
    const auto check = [] (const auto& draw)
    {
        const auto ink = inkOf (pictureOf (40, 40, [&] (juce::Graphics& g) { g.setColour (juce::Colours::white); draw (g); }));
        CHECK (ink.getWidth() >= 6);
        CHECK (juce::Rectangle<int> (7, 7, 26, 26).contains (ink));
    };

    for (int i = 1; i <= (int) Icon::more; ++i)
    {
        INFO ("icon " << i);
        check ([i] (juce::Graphics& g) { drawIcon (g, (Icon) i, { 8.0f, 8.0f, 24.0f, 24.0f }, 24.0f); });
    }
}

TEST_CASE ("kinds of sounds differ in color and icon, and unknown ones have a neutral look", "[ui][look]")
{
    std::set<juce::uint32> colors;
    std::set<Icon> icons;

    for (auto& kind : kindLooks())
    {
        INFO (kind.id);
        CHECK (colors.insert (kind.color.getARGB()).second);
        CHECK (icons.insert (kind.icon).second);
        CHECK (&kindLook (kind.id) == &kind);
        CHECK (std::ranges::any_of (trackPalette(), [&] (auto& c) { return c.color == kind.color; }));     // so that a track can have it
    }

    CHECK (kindLook ("record").color == color::record);
    CHECK (kindLook ("something new").icon == Icon::music);
}

TEST_CASE ("sharps, flats and naturals are drawn although the typeface has none", "[ui][look][text]")
{
    LookAndFeel theme;
    const auto draw = [] (const juce::String& text, TextStyle style = TextStyle::title)
    {
        return pictureOf (60, 30, [&] (juce::Graphics& g) { g.setColour (juce::Colours::white); drawText (g, text, style, { 2, 2, 56, 26 }); });
    };

    const auto plain = draw ("F");
    std::vector<juce::Image> signs;

    for (const auto* text : { "F\xe2\x99\xaf", "F\xe2\x99\xad", "F\xe2\x99\xae" })
    {
        const auto picture = draw (utf8 (text));
        const auto ink = inkOf (picture), letter = inkOf (plain);
        CHECK (ink.getRight() >= letter.getRight() + 3);
        CHECK (ink.getRight() <= 2 + (int) std::ceil (textWidth (utf8 (text), TextStyle::title)) + 1);       // measured as it is drawn
        for (auto& other : signs) CHECK_FALSE (isSame (picture, other));
        signs.push_back (picture);
    }

    // Not what stands in for them while the line is laid out.
    CHECK_FALSE (isSame (signs[0], draw (utf8 ("F\xe2\x80\xa1"))));
    CHECK (textWidth (utf8 ("C\xe2\x99\xaf minor"), TextStyle::body) > textWidth ("C minor", TextStyle::body));
}
