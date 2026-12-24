#include "UiFixture.h"
#include "devices/Catalog.h"
#include "ui/controls/Knob.h"
#include "ui/devices/DevicePanel.h"
#include "ui/theme/DeviceSurface.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Kinds.h"
#include "ui/theme/TrackColors.h"
#include <catch2/catch_test_macros.hpp>
#include <numeric>
#include <set>

using namespace daw;
using namespace daw::ui;

namespace
{
juce::String utf8 (const char* text)       { return juce::String (juce::CharPointer_UTF8 (text)); }

double luminance (juce::Colour c)
{
    const auto part = [] (float v) { return v <= 0.04045f ? v / 12.92 : std::pow ((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * part (c.getFloatRed()) + 0.7152 * part (c.getFloatGreen()) + 0.0722 * part (c.getFloatBlue());
}

double contrast (juce::Colour a, juce::Colour b)
{
    const auto [low, high] = std::minmax ({ luminance (a), luminance (b) });
    return (high + 0.05) / (low + 0.05);
}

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

TEST_CASE ("every device in the catalog has a face of its own", "[ui][look]")
{
    std::set<std::string_view> glyphs;

    for (auto& type : devices::catalog())
    {
        INFO (type.id);
        REQUIRE (DeviceLook::all().contains (type.id));
        const auto& look = DeviceLook::of (type.id);
        CHECK (glyphs.insert (look.glyph).second);

        // Text in the header and on the plate, and ink on its sign and on what is chosen.
        for (const auto shade : { look.plate().top, look.plate().bottom, look.header().top, look.header().bottom })
        {
            CHECK (contrast (color::text, shade) >= 7.0);
            CHECK (contrast (color::text2, shade) >= 4.5);
        }
        for (const auto shade : { look.plate().top, look.plate().bottom }) CHECK (contrast (look.heading(), shade) >= 4.5);
        CHECK (contrast (color::ink, look.accent) >= 4.5);
        CHECK (contrast (color::ink, look.face().bottom) >= 4.5);
        CHECK (contrast (look.accent, look.glass().bottom) >= 4.5);
        CHECK (look.accent != color::proposal);         // that color says that the assistant did it
    }

    CHECK (DeviceLook::all().size() == devices::catalog().size());
    const auto& other = DeviceLook::of ("a plugin from elsewhere");
    CHECK (other.glyph != nullptr);
    CHECK (DeviceLook::of ({}).glyph == other.glyph);
}

TEST_CASE ("signs and icons stay inside of their grid", "[ui][look]")
{
    const auto check = [] (const auto& draw)
    {
        const auto ink = inkOf (pictureOf (40, 40, [&] (juce::Graphics& g) { g.setColour (juce::Colours::white); draw (g); }));
        CHECK (ink.getWidth() >= 6);
        CHECK (juce::Rectangle<int> (7, 7, 26, 26).contains (ink));
    };

    for (auto& [id, look] : DeviceLook::all())
    {
        INFO (id);
        check ([&, glyph = look.glyph] (juce::Graphics& g) { drawGlyph (g, glyph, { 20.0f, 20.0f }, 24.0f); });
    }

    for (int i = 1; i <= (int) Icon::brush; ++i)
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

TEST_CASE ("devices of nearly the same hue have signs that can be told apart where they are small", "[ui][look]")
{
    constexpr int side = 16;        // around a sign of 13 points, as the browser shows them
    struct Sign { std::string_view id; juce::Colour hue; std::vector<float> ink; };
    std::vector<Sign> signs;

    for (auto& [id, look] : DeviceLook::all())
    {
        const auto picture = pictureOf (side, side, [&, glyph = look.glyph] (juce::Graphics& g) { g.setColour (juce::Colours::white); drawGlyph (g, glyph, { 8.0f, 8.0f }, 13.0f); });
        Sign sign { id, look.accent, {} };
        for (int i = 0; i < side * side; ++i) sign.ink.push_back (picture.getPixelAt (i % side, i / side).getFloatAlpha());
        signs.push_back (std::move (sign));
    }

    const auto shared = [] (const Sign& a, const Sign& b) { return std::inner_product (a.ink.begin(), a.ink.end(), b.ink.begin(), 0.0); };
    const auto distance = [] (juce::Colour a, juce::Colour b)
    {
        return std::abs (a.getRed() - b.getRed()) + std::abs (a.getGreen() - b.getGreen()) + std::abs (a.getBlue() - b.getBlue());
    };

    for (auto& a : signs)
        for (auto& b : signs)
        {
            if (a.id >= b.id || distance (a.hue, b.hue) >= 80) continue;
            INFO (a.id << " and " << b.id);
            CHECK (shared (a, b) / std::sqrt (shared (a, a) * shared (b, b)) < 0.7);
        }
}

TEST_CASE ("plates and glass cover all pixels at every density, and are not copied from pictures", "[ui][look]")
{
    LookAndFeel theme;
    ImageCache::get().clear();

    for (auto* id : { "filter", "bass808", "instrument", "compressor", "reverb", "saturator" })
        for (const float scale : { 1.0f, 1.25f, 1.5f, 1.75f, 2.0f })
            for (const bool isGlass : { false, true })
            {
                INFO (id << (isGlass ? ", glass, " : ", plate, ") << scale);
                const auto& look = DeviceLook::of (id);
                const juce::Rectangle<int> area (0, 0, 60, 231);
                const auto over = [&] (juce::Colour behind)
                {
                    return pictureOf (130, 470, [&] (juce::Graphics& g)
                    {
                        g.fillAll (behind);
                        g.addTransform (juce::AffineTransform::translation (3.0f, 1.0f).scaled (scale));
                        g.reduceClipRegion (area);
                        if (isGlass) drawGlass (g, area, look); else drawPlate (g, area, look);
                    });
                };

                // What lies behind would show wherever two rows meet inside a pixel.
                const auto light = over (juce::Colours::white), dark = over (juce::Colours::black);
                const auto pixels = (area.translated (3, 1).toFloat() * scale).getSmallestIntegerContainer();
                int seen = 0, jumps = 0;
                for (int y = pixels.getY(); y < pixels.getBottom(); ++y)
                {
                    for (int x : { pixels.getX(), 40, pixels.getRight() - 1 }) seen += light.getPixelAt (x, y) != dark.getPixelAt (x, y);
                    if (y > pixels.getY()) jumps += std::abs (light.getPixelAt (40, y).getGreen() - light.getPixelAt (40, y - 1).getGreen()) > 8;
                }
                CHECK (seen == 0);
                if (isGlass || (look.texture != Texture::wood && look.texture != Texture::grille)) CHECK (jumps == 0);
            }

    CHECK (ImageCache::get().size() == 0);
}

TEST_CASE ("glass is dark, lit from below by its device", "[ui][look]")
{
    LookAndFeel theme;
    const auto& look = DeviceLook::of ("filter");
    const auto glass = pictureOf (200, 120, [&] (juce::Graphics& g) { drawGlass (g, { 0, 0, 200, 120 }, look, 0.3f); finishGlass (g, { 0, 0, 200, 120 }, juce::Colours::red, juce::Colours::lime); });
    CHECK (luminance (glass.getPixelAt (100, 110)) > luminance (glass.getPixelAt (100, 30)));
    CHECK (luminance (glass.getPixelAt (100, 30)) < 0.02);
    CHECK (glass.getPixelAt (0, 0).getRed() > 200);             // the corners are what is behind it
    CHECK (glass.getPixelAt (0, 119).getGreen() > 200);
}

TEST_CASE ("a plate painted in parts is the same as in one go", "[ui][look]")
{
    LookAndFeel theme;
    for (auto* id : { "filter", "wavetable", "delay", "reverb", "eq", "compressor", "drum", "instrument", "saturator" })
        for (const float scale : { 1.0f, 1.25f, 1.5f, 2.0f })
        {
            INFO (id << " at " << scale);
            const auto& look = DeviceLook::of (id);
            const juce::Rectangle<int> all (0, 0, 120, 90);
            const auto draw = [&] (const std::function<void (juce::Graphics&)>& paint)
            {
                return pictureOf ((int) (120.0f * scale), (int) (90.0f * scale), [&] (juce::Graphics& g) { g.addTransform (juce::AffineTransform::scale (scale)); paint (g); });
            };

            const auto whole = draw ([&] (juce::Graphics& g) { drawPlate (g, all, look); });
            const auto parts = draw ([&] (juce::Graphics& g)
            {
                for (int y = 0; y < 90; y += 17)
                {
                    const juce::Graphics::ScopedSaveState state (g);
                    g.reduceClipRegion (0, y, 120, 17);
                    drawPlate (g, all, look);
                }
            });
            CHECK (isSame (whole, parts));
            CHECK (whole.getPixelAt (60, 45).isOpaque());
        }
}

TEST_CASE ("a knob's cap differs by its device, and its arc is as long as its value", "[ui][look]")
{
    LookAndFeel theme;
    const auto draw = [] (Cap cap, double value) { return pictureOf (58, 58, [&] (juce::Graphics& g) { drawKnob (g, { 0, 0, 58, 58 }, value, 0.0, juce::Colour (0xffd98a4e), false, true, cap); }); };
    std::vector<juce::Image> seen;
    for (auto cap : { Cap::slate, Cap::metal, Cap::bone, Cap::scallop, Cap::candy, Cap::halo, Cap::disc })
    {
        INFO ((int) cap);
        const auto picture = draw (cap, 0.5);
        for (auto& other : seen) CHECK_FALSE (isSame (picture, other));
        seen.push_back (picture);
        CHECK_FALSE (isSame (picture, draw (cap, 0.6)));
    }
}

TEST_CASE ("a panel in the chain has its device's plate, and displays round their corners toward it", "[ui][look][devices]")
{
    test::UiFixture ui { "a = track.add('A'); device.add(a, 'filter')" };
    ui.view->setSize (1440, 900);
    ui.view->state().selectTrack (1);
    ui.view->views().open (View::sound);
    auto* panel = test::UiFixture::find<DevicePanel> (*ui.view->views().pane (View::sound));
    REQUIRE (panel != nullptr);

    juce::Component inside;
    inside.setBounds (20, 100, 50, 50);
    panel->addChildComponent (inside);
    const auto& look = DeviceLook::of ("filter");
    CHECK (colorBehind (inside, 10) == look.plateAt (110.5f / (float) panel->getHeight()));
    CHECK (colorBehind (*ui.view->layoutHost().groupOf (View::sound), 10) == color::panel);
    CHECK (look.plateAt (0.0f) != color::panel);
    panel->removeChildComponent (&inside);
}
