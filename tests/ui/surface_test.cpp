#include "DemoSong.h"
#include "UiFixture.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Surface.h"
#include "ui/theme/TrackColors.h"
#include "ui/controls/Button.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace daw::ui;
using Catch::Matchers::WithinAbs;

namespace
{
/** A picture to draw on in the coordinates of a view, at some density and place on the screen. */
struct Canvas
{
    explicit Canvas (float s, juce::Point<int> origin = {}) : image (juce::Image::ARGB, 400, 400, true, juce::SoftwareImageType()), g (image)
    {
        g.addTransform (juce::AffineTransform::scale (s));
        g.setOrigin (origin);
        ImageCache::get().clear();
    }

    juce::Colour at (int x, int y) const    { return image.getPixelAt (x, y); }
    juce::Image image;
    juce::Graphics g;
};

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
}

TEST_CASE ("the image cache is bounded and keeps what is in use", "[ui][surface]")
{
    Canvas canvas (1.0f);
    auto& cache = ImageCache::get();
    int drawn = 0;
    const auto draw = [&] (int look) { drawCached (canvas.g, PixelGrid (canvas.g), ImageCache::Kind::dot, { 0, 0, 4, 4 }, { (juce::uint32) look }, [&] (juce::Graphics&, juce::Rectangle<float>) { ++drawn; }); };

    for (int i = 1; i <= 3 * ImageCache::capacity; ++i)
    {
        draw (0);
        draw (i);
    }

    CHECK (cache.size() == ImageCache::capacity);
    CHECK (drawn == 3 * ImageCache::capacity + 1);      // the one in constant use was drawn once

    LookAndFeel theme;                                  // a new theme starts without old pictures
    CHECK (cache.size() == 0);
    draw (0);
    CHECK (drawn == 3 * ImageCache::capacity + 2);
}

TEST_CASE ("cached pictures have the pixels of the screen they are for", "[ui][surface]")
{
    for (const float scale : { 1.0f, 1.25f, 1.5f, 2.0f })
    {
        Canvas canvas (scale);
        juce::Rectangle<int> asked;
        drawCached (canvas.g, PixelGrid (canvas.g), ImageCache::Kind::dot, { 8, 8, 40, 20 }, { 1 }, [&] (juce::Graphics& g, juce::Rectangle<float> area)
        {
            CHECK_THAT (g.getInternalContext().getPhysicalPixelScaleFactor(), WithinAbs (scale, 1e-4));
            asked = area.toNearestInt();
            g.setColour (juce::Colours::white);
            g.fillRect (area);
        });

        CHECK (asked == juce::Rectangle<int> (40, 20));

        // Whole pixels up to the edge: nothing was resampled.
        const auto place = (juce::Rectangle<float> (8, 8, 40, 20) * scale).toNearestInt();
        CHECK (canvas.at (place.getX(), place.getY()) == juce::Colours::white);
        CHECK (canvas.at (place.getRight() - 1, place.getBottom() - 1) == juce::Colours::white);
        CHECK (canvas.at (place.getX() - 1, place.getY()).isTransparent());
        CHECK (canvas.at (place.getRight(), place.getBottom() - 1).isTransparent());
    }
}

TEST_CASE ("the system's renderer copies cached pictures pixel by pixel", "[ui][surface]")
{
    // Dots of single pixels show at once if a copy is blended with its neighbors.
    for (const float scale : { 1.0f, 1.25f, 1.5f, 2.0f })
    {
        ImageCache::get().clear();
        juce::Image image (juce::Image::ARGB, 160, 160, true, juce::NativeImageType());
        juce::Rectangle<int> place;
        {
            juce::Graphics g (image);
            g.addTransform (juce::AffineTransform::scale (scale));
            const PixelGrid grid (g);
            const juce::Rectangle<float> area (7, 11, 40, 20);
            place = (grid.snapped (area) * scale).toNearestInt();
            drawCached (g, grid, ImageCache::Kind::dot, area, { 1 }, [&] (juce::Graphics& to, juce::Rectangle<float> r)
            {
                to.fillAll (juce::Colours::black);
                to.setColour (juce::Colours::white);
                for (int y = 0; y < grid.count (r.getHeight()); ++y)
                    for (int x = y % 2; x < grid.count (r.getWidth()); x += 2) to.fillRect (juce::Rectangle<float> ((float) x, (float) y, 1, 1) / scale);
            });
        }

        int most = 0, outside = 0;
        const juce::Image::BitmapData pixels (image, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < image.getHeight(); ++y)
            for (int x = 0; x < image.getWidth(); ++x)
            {
                const auto found = pixels.getPixelColour (x, y);
                if (place.contains (x, y)) most = std::max (most, std::abs (found.getRed() - ((x - place.getX() + y - place.getY()) % 2 == 0 ? 255 : 0)));
                else                       outside = std::max (outside, (int) found.getAlpha());
            }

        CAPTURE (scale);
        CHECK (most <= 1);
        CHECK (outside == 0);
    }
}

TEST_CASE ("lines are equally thick wherever a view lies", "[ui][surface]")
{
    for (const float scale : { 1.0f, 1.25f, 1.5f, 1.75f, 2.0f })
        for (int origin = 0; origin < 8; ++origin)
        {
            Canvas canvas (scale, { origin, origin });
            const PixelGrid grid (canvas.g);
            canvas.g.setColour (juce::Colours::white);
            canvas.g.fillRect (grid.across (0, 20, 50));

            int full = 0, partial = 0;
            for (int y = 0; y < 200; ++y)
                if (const auto alpha = canvas.at (juce::roundToInt ((float) (origin + 25) * scale), y).getAlpha(); alpha == 255) ++full;
                else if (alpha > 0) ++partial;

            CAPTURE (scale, origin);
            CHECK (full == (scale > 1.5f ? 2 : 1));
            CHECK (partial == 0);
        }
}

TEST_CASE ("a view looks the same painted at once and in parts", "[ui][surface]")
{
    // Clips that begin anywhere must not move a line, also far from the origin of the screen.
    daw::test::UiFixture ui { daw::test::demoSong };
    REQUIRE (ui.problem.empty());
    auto& view = *ui.view;
    view.setSize (1300, 860);
    const juce::Rectangle<int> area (0, 0, 2280, 1510);

    struct Screen
    {
        std::unique_ptr<juce::ImageType> renderer;
        std::vector<float> scales;
    };

    // With the renderer of the system too, where that is another one, at the densities its screens have.
    std::vector<Screen> screens;
    screens.push_back ({ std::make_unique<juce::SoftwareImageType>(), { 1.0f, 1.25f, 1.5f, 1.75f } });
   #if JUCE_MAC
    screens.push_back ({ std::make_unique<juce::NativeImageType>(), { 1.0f, 2.0f } });
   #elif JUCE_WINDOWS
    screens.push_back ({ std::make_unique<juce::NativeImageType>(), { 1.0f, 1.25f, 1.5f, 1.75f } });
   #endif

    for (const auto& [renderer, scales] : screens)
        for (const float scale : scales)
            for (const auto origin : { juce::Point<int>(), juce::Point<int> (3, 601) })
            {
                const auto paint = [&] (juce::Image& to, juce::Rectangle<int> part)
                {
                    juce::Graphics g (to);
                    g.reduceClipRegion (part);
                    g.addTransform (juce::AffineTransform::scale (scale));
                    g.setOrigin (origin);
                    view.paintEntireComponent (g, true);
                };

                const auto place = ((view.getLocalBounds() + origin).toFloat() * scale).getSmallestIntegerContainer().getIntersection (area);
                juce::Image whole (juce::Image::ARGB, place.getRight(), place.getBottom(), true, *renderer), parts = whole.createCopy();
                paint (whole, whole.getBounds());
                for (int y = 0; y < parts.getHeight(); y += 137)
                    for (int x = 0; x < parts.getWidth(); x += 253) paint (parts, { x, y, 253, 137 });

                // The renderer may round a smooth edge otherwise where a part begins, which is a pixel here
                // and there. A line that moved is a whole row of them.
                const juce::Image::BitmapData a (whole, juce::Image::BitmapData::readOnly), b (parts, juce::Image::BitmapData::readOnly);
                int different = 0;
                juce::Rectangle<int> where;
                for (int y = 0; y < whole.getHeight(); ++y)
                    for (int x = 0; x < whole.getWidth(); ++x)
                    {
                        const auto p = a.getPixelColour (x, y), q = b.getPixelColour (x, y);
                        if (std::abs (p.getRed() - q.getRed()) > 4 || std::abs (p.getGreen() - q.getGreen()) > 4 || std::abs (p.getBlue() - q.getBlue()) > 4)
                        {
                            ++different;
                            where = where.getUnion ({ x, y, 1, 1 });
                        }
                    }
                CAPTURE (renderer->getTypeID(), scale, origin.y, where.toString());
                CHECK (different < 10);
            }
}

TEST_CASE ("a value fills its field up to a straight end without new pictures", "[ui][surface]")
{
    for (const float scale : { 1.0f, 1.25f, 2.0f })
    {
        Canvas canvas (scale);
        const juce::Rectangle<float> field (8, 8, 80, 20);
        const auto at = [&] (float x, float y) { return canvas.at ((int) (x * scale), (int) (y * scale)).getAlpha(); };
        drawValue (canvas.g, field, 40, juce::Colours::red, size::radiusItem);
        const int pictures = ImageCache::get().size();
        CAPTURE (scale);
        CHECK (at (8, 8) < 128);                // round where the field is
        CHECK (at (47.2f, 8.4f) == 255);        // straight where the value ends
        CHECK (at (48.9f, 16) == 0);
        CHECK (at (40, 27.6f) == 0);            // the light under the field stays

        for (float width = 0; width <= 80; ++width) drawValue (canvas.g, field, width, juce::Colours::red, size::radiusItem);
        CHECK (ImageCache::get().size() == pictures);
        CHECK (at (87.2f, 8.4f) < 128);         // and round again when it is full
    }
}

TEST_CASE ("a header has no line toward its own panel", "[ui][surface]")
{
    Canvas canvas (1.0f);
    drawRaised (canvas.g, { 10, 10, 100, 27 }, Shade (juce::Colours::grey), size::radiusSheet, topCorners);
    CHECK (canvas.at (50, 36) == juce::Colours::grey);
}

TEST_CASE ("corners follow the size of the shape", "[ui][surface]")
{
    CHECK (cornerRadius (90, 22, size::radiusControl) == size::radiusControl);
    CHECK (cornerRadius (6, 40, size::radiusItem) == 1.5f);
    CHECK (cornerRadius (40, 8, size::radiusItem) == 2.0f);
    CHECK (cornerRadius (40, 8, 1.0f) == 1.0f);
    CHECK (innerRadius (size::radiusControl, 2.0f) == size::radiusNote);
    CHECK (innerRadius (2.0f, 4.0f) == 0.0f);

    const auto cornerOf = [] (float width)
    {
        Canvas canvas (1.0f);
        drawClip (canvas.g, { 10, 10, width, 40 }, juce::Colours::red, juce::Colours::blue, clipBandHeight);
        return canvas.at (10, 10).getAlpha();
    };
    CHECK (cornerOf (60) < 128);
    CHECK (cornerOf (11) == 255);       // a narrow clip is square
}

TEST_CASE ("only the wanted corners are round and shapes stay in their area", "[ui][surface]")
{
    for (const float scale : { 1.0f, 1.25f, 2.0f })
    {
        const auto area = juce::Rectangle<float> (8, 8, 40, 24);
        const auto pixels = (area * scale).toNearestInt();
        const auto check = [&] (Canvas& c, bool isTopRound, bool isBottomRound)
        {
            CHECK ((c.at (pixels.getX(), pixels.getY()).getAlpha() < 128) == isTopRound);
            CHECK ((c.at (pixels.getRight() - 1, pixels.getBottom() - 1).getAlpha() < 128) == isBottomRound);
            for (int x = 0; x < 200; ++x)
                for (int y = 0; y < 200; ++y)
                    if (! pixels.contains (x, y) && ! c.at (x, y).isTransparent()) { FAIL_CHECK ("painted outside at " << x << ", " << y); return; }
        };

        Canvas flat (scale), raised (scale), sunk (scale), step (scale);
        fillRounded (flat.g, area, juce::Colours::red, size::radiusControl, topCorners);
        check (flat, true, false);
        drawRaised (raised.g, area, shade::face, size::radiusControl);
        check (raised, true, true);
        drawSunk (sunk.g, area, size::radiusControl);
        check (sunk, true, true);
        drawStep (step.g, area, { juce::Colours::red, 127 });
        check (step, true, true);
    }
}

TEST_CASE ("a see-through well has one tone", "[ui][surface]")
{
    Canvas canvas (2.0f);
    canvas.g.fillAll (color::panel);
    drawSunk (canvas.g, { 0.0f, 0.0f, 60.0f, 17.0f }, size::radiusItem, color::ground.withAlpha (0.55f));
    for (int y = 4; y < 31; ++y) CHECK (canvas.at (60, y) == canvas.at (60, 10));
    CHECK (canvas.at (60, 33).getBrightness() > color::panel.getBrightness());         // the light line below it
}

TEST_CASE ("large and small shapes look the same", "[ui][surface]")
{
    // The large one is drawn directly, the small one copied from the cache.
    Canvas small (1.0f), large (1.0f);
    drawRaised (small.g, { 10, 10, 60, 22 }, Shade (juce::Colours::grey), size::radiusControl);
    drawRaised (large.g, { 10, 10, 380, 22 }, Shade (juce::Colours::grey), size::radiusControl);
    for (int y = 8; y < 36; ++y)
        for (int x = 8; x < 40; ++x)
            if (small.at (x, y) != large.at (x, y)) { FAIL_CHECK ("differs at " << x << ", " << y); return; }
}

TEST_CASE ("a large shape shades evenly from top to bottom", "[ui][surface]")
{
    for (const float scale : { 1.0f, 1.25f, 2.0f })
    {
        Canvas canvas (scale);
        canvas.g.fillAll (juce::Colours::red);
        drawRaised (canvas.g, { 10, 10, 100, 150 }, shade::strip, size::radiusGroup);
        const auto pixel = [&] (float y) { return juce::roundToInt (y * scale); };
        const int foot = pixel (160.0f) - 2;

        for (int y = pixel (10.0f) + 2; y < foot; ++y)
        {
            INFO ("row " << y << " at " << scale);
            const auto wanted = shade::strip.top.interpolatedWith (shade::strip.bottom, ((float) y + 0.5f - 10.0f * scale) / (149.0f * scale));
            const auto drawn = canvas.at (pixel (60.0f), y);
            CHECK (std::abs (drawn.getRed() - wanted.getRed()) <= 1);
            CHECK (std::abs (drawn.getBlue() - wanted.getBlue()) <= 1);
            if (y > pixel (17.0f) && y < pixel (152.0f)) CHECK (canvas.at (pixel (10.0f) + 1, y) == drawn);      // up to the edge
        }
    }
}

TEST_CASE ("sheet corners cost nothing where nothing changed", "[ui][surface]")
{
    Canvas canvas (1.0f);
    canvas.g.reduceClipRegion (100, 0, 20, 300);
    drawSheetCorners (canvas.g, { 0, 0, 300, 300 });
    CHECK (ImageCache::get().size() == 0);

    Canvas corner (1.0f);
    corner.g.fillAll (juce::Colours::white);
    drawSheetCorners (corner.g, { 0, 0, 300, 300 });
    CHECK (corner.at (0, 0) == color::ground);
    CHECK (corner.at (299, 299) == color::ground);
    CHECK (corner.at (7, 7) == juce::Colours::white);
}

TEST_CASE ("sheet corners reach every pixel that the sheet touches", "[ui][surface]")
{
    // From 7.5 to 157.5 on the screen, so its contents fill the pixels 7 to 157.
    Canvas canvas (1.5f);
    canvas.g.setColour (juce::Colours::white);
    canvas.g.fillRect (juce::Rectangle<float>::leftTopRightBottom (7.0f / 1.5f, 7.0f / 1.5f, 158.0f / 1.5f, 158.0f / 1.5f));
    drawSheetCorners (canvas.g, { 5, 5, 100, 100 });
    for (int place : { 7, 157 }) CHECK (canvas.at (place, place) == color::ground);
}

TEST_CASE ("a translucent well is even from top to bottom", "[ui][surface]")
{
    Canvas canvas (1.0f);
    canvas.g.fillAll (juce::Colours::grey);
    drawSunk (canvas.g, { 10, 10, 60, 30 }, size::radiusControl, juce::Colours::black.withAlpha (0.4f));
    for (int y = 13; y < 39; ++y) CHECK (canvas.at (40, y) == canvas.at (40, 20));
}

TEST_CASE ("the record icon is one solid disc", "[ui][surface]")
{
    Canvas canvas (4.0f);
    canvas.g.setColour (juce::Colours::red);
    drawIcon (canvas.g, Icon::record, { 0, 0, 24, 24 }, 16.0f, true);
    int x = 48;
    while (canvas.at (x, 48) == juce::Colours::red) ++x;        // out from the center to the edge
    CHECK (canvas.at (x + 2, 48).getAlpha() == 0);
    CHECK (x > 60);
}

TEST_CASE ("text can be read on every surface it is meant for", "[ui][surface]")
{
    CHECK (contrast (color::text3, color::panel) >= 5.0);
    CHECK (contrast (color::text3, color::raised) >= 4.5);
    CHECK (contrast (color::text2, color::row) >= 5.0);
    CHECK (contrast (color::text2, color::menu) >= 5.0);
    CHECK (contrast (color::mutedName, color::mutedClip) >= 4.2);

    for (auto& [name, base] : trackPalette())
    {
        CAPTURE (name);
        const auto& c = TrackColors::of (base);
        CHECK (contrast (color::ink, c.base) >= 5.0);
        CHECK (contrast (color::ink, shade::of (c.base).bottom) >= 5.0);
        CHECK (contrast (c.mark, c.body) >= 3.75);
    }
}

TEST_CASE ("a button never paints outside of its bounds", "[ui][surface]")
{
    LookAndFeel theme;
    Button button { "Go", Icon::none, "Go", Button::Face::solid };
    button.setSize (60, size::controlHeight);
    Canvas canvas (1.0f);
    button.paintButton (canvas.g, false, false);
    CHECK (canvas.at (30, size::controlHeight - 1).getAlpha() > 0);     // the shade under it is inside
    CHECK (canvas.at (30, size::controlHeight).isTransparent());
}

TEST_CASE ("what is on but disabled is quieter than what can be pressed", "[ui][surface]")
{
    LookAndFeel theme;
    const auto faceOf = [] (bool isOn, bool isEnabled)
    {
        Button button { "Go", Icon::none, "Go", Button::Face::solid };
        button.setSize (60, size::controlHeight);
        button.setToggleState (isOn, juce::dontSendNotification);
        button.setEnabled (isEnabled);
        Canvas canvas (1.0f);
        button.paintButton (canvas.g, false, false);
        return canvas.at (6, 10);
    };
    CHECK (luminance (faceOf (true, false)) < 0.3 * luminance (faceOf (true, true)));
    CHECK (luminance (faceOf (true, false)) > luminance (faceOf (false, false)));       // and still seen to be on
    CHECK (contrast (color::ink, faceOf (true, false)) >= 3.5);
    CHECK (contrast (color::textOff, color::valueOff) >= 2.5);
}

TEST_CASE ("a call-out hides what is behind it", "[ui][surface]")
{
    LookAndFeel look;
    juce::Component parent, content;
    parent.setSize (400, 400);
    content.setSize (100, 60);
    juce::CallOutBox box (content, { 0, 0, 10, 10 }, &parent);
    Canvas canvas (1.0f);
    juce::Path outline;
    outline.addRoundedRectangle (20.0f, 20.0f, 100.0f, 60.0f, look.getCallOutBoxCornerSize (box));
    juce::Image shadow;
    look.drawCallOutBoxBackground (box, canvas.g, outline, shadow);
    CHECK (canvas.at (70, 50) == color::menu);
}
