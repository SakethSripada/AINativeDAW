#include "AmpRig.h"
#include "ui/theme/DeviceSurface.h"

namespace daw::ui
{
namespace
{
/** Columns and rows of speakers in each of the cabinets, and how wide their box is for its height. */
struct Build { int columns, rows; float shape; bool isOpen; };

constexpr Build builds[] { { 0, 0, 1.0f, false }, { 1, 1, 1.05f, true }, { 1, 1, 1.15f, true }, { 2, 1, 1.72f, true }, { 2, 2, 1.06f, false }, { 2, 2, 1.06f, false }, { 2, 4, 0.72f, false } };
}

void AmpRig::refresh()
{
    if (file.refresh()) renewShape();

    const float now = device.workspace.transport.isPlaying() ? juce::jlimit (0.0f, 1.0f, 1.0f + (device.meter (1) + 6.0f) / 40.0f) : 0.0f;
    const float next = juce::jmax (now, loudness * 0.86f - 0.002f, 0.0f);
    if (std::exchange (loudness, next) != next) repaint (cabinet().box.getSmallestIntegerContainer());
    DeviceDisplay::refresh();
}

AmpRig::Cabinet AmpRig::cabinet() const
{
    const auto& build = builds[(std::size_t) juce::jlimit (0, (int) std::size (builds) - 1, device.choice ("cabinet"))];
    if (build.columns == 0 || file.isUsed()) return {};

    const auto area = getLocalBounds().toFloat().reduced (14.0f, 10.0f);
    const float height = juce::jmin (area.getHeight(), area.getWidth() * 0.86f / build.shape);
    Cabinet c;
    c.box = juce::Rectangle<float> (height * build.shape, height).withCentre (area.getCentre()).withBottomY (area.getBottom());

    const auto cloth = c.box.reduced (height * 0.065f);
    const float wide = cloth.getWidth() / (float) build.columns, tall = cloth.getHeight() / (float) build.rows;
    c.radius = 0.455f * juce::jmin (wide, tall);
    for (int row = 0; row < build.rows; ++row)
        for (int column = 0; column < build.columns; ++column)
            c.cones.push_back ({ cloth.getX() + wide * ((float) column + 0.5f), cloth.getY() + tall * ((float) row + 0.5f) });
    return c;
}

juce::Point<float> AmpRig::microphone (const Cabinet& c) const
{
    return c.cones.front().translated (value ("micPosition") * 0.01f * c.radius, value ("micDistance") * 0.01f * farthest());
}

std::vector<DeviceDisplay::Handle> AmpRig::handles() const
{
    const auto c = cabinet();
    if (c.cones.empty()) return {};
    const auto middle = c.cones.front();
    const auto positionAt = [middle, r = c.radius] (float x) { return 100.0 * (x - middle.x) / r; };
    const auto distanceAt = [middle, far = farthest()] (float y) { return 100.0 * (y - middle.y) / far; };
    return { { "Microphone", microphone (c), { "micPosition", positionAt }, { "micDistance", distanceAt } } };
}

void AmpRig::drawGround (juce::Graphics& g)
{
    // A floor, on which the cabinet stands.
    const auto area = getLocalBounds().toFloat();
    const float floor = area.getBottom() - 24.0f;
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::white.withAlpha (0.055f), floor, juce::Colours::white.withAlpha (0.015f), area.getBottom()));
    g.fillRect (area.withTop (floor));
}

void AmpRig::drawShape (juce::Graphics& g)
{
    const auto c = cabinet();
    if (c.cones.empty())
    {
        g.setColour (color::text2);
        drawText (g, file.isUsed() ? file.text() : juce::String ("No cabinet"), TextStyle::strong, getLocalBounds().withSizeKeepingCentre (getWidth() - 20, 18), juce::Justification::centred);
        g.setColour (color::text3);
        drawText (g, file.isUsed() ? "Your own cabinet" : "The amplifier alone", TextStyle::small, getLocalBounds().withSizeKeepingCentre (getWidth() - 20, 16).translated (0, 18), juce::Justification::centred);
        return;
    }

    // The more of the room is heard, the more light falls on its wall.
    if (const float room = value ("room") * 0.01f; room > 0.0f)
        for (int i = 1; i <= 5; ++i)
        {
            const float grow = (float) i * 17.0f;
            g.setColour (device.color().withAlpha (0.17f * room * (1.0f - (float) i / 6.5f)));
            g.drawRoundedRectangle (c.box.expanded (grow, grow * 0.8f), 14.0f + grow, 1.6f);
        }

    const bool isDark = device.choice ("cabinet") == 5, isOpen = builds[(std::size_t) device.choice ("cabinet")].isOpen;
    const float edge = c.box.getHeight() * 0.05f;
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (c.box.translated (0.0f, 4.0f).expanded (2.0f, 1.0f), 9.0f);
    drawRaised (g, c.box, isOpen ? Shade { juce::Colour (0xff6b4f36), juce::Colour (0xff463222) } : Shade { juce::Colour (0xff343334), juce::Colour (0xff1f1e1f) }, 8.0f);
    const auto cloth = c.box.reduced (edge);
    const auto woven = isDark ? juce::Colour (0xff222226) : isOpen ? juce::Colour (0xff8a7452) : juce::Colour (0xff3b3835);
    g.setGradientFill (juce::ColourGradient::vertical (woven.brighter (0.05f), cloth.getY(), woven.darker (0.55f), cloth.getBottom()));
    g.fillRoundedRectangle (cloth, 4.0f);

    // The cones shimmer through the cloth.
    for (auto cone : c.cones)
    {
        const auto disc = juce::Rectangle<float> (2.0f * c.radius, 2.0f * c.radius).withCentre (cone);
        g.setColour (juce::Colours::black.withAlpha (0.42f));
        g.fillEllipse (disc);
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.55f), cone, juce::Colours::black.withAlpha (0.08f), cone.translated (c.radius, 0.0f), true));
        g.fillEllipse (disc.reduced (c.radius * 0.10f));
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawEllipse (disc.reduced (c.radius * 0.02f), 1.0f);
        g.drawEllipse (disc.reduced (c.radius * 0.14f), 0.8f);
        g.setColour (juce::Colours::white.withAlpha (0.13f));
        g.fillEllipse (disc.withSizeKeepingCentre (c.radius * 0.56f, c.radius * 0.56f));
    }

    juce::RectangleList<float> threads;
    for (float y = cloth.getY() + 1.5f; y < cloth.getBottom(); y += 3.0f) threads.addWithoutMerging ({ cloth.getX(), y, cloth.getWidth(), 0.8f });
    for (float x = cloth.getX() + 1.5f; x < cloth.getRight(); x += 3.0f) threads.addWithoutMerging ({ x, cloth.getY(), 0.8f, cloth.getHeight() });
    g.setColour (juce::Colours::black.withAlpha (0.20f));
    g.fillRectList (threads);
    g.setColour (device.color().withAlpha (0.55f));
    g.drawRoundedRectangle (cloth, 4.0f, 1.2f);

    // From the middle of the cone, where it is bright, to the edge.
    const auto middle = c.cones.front();
    g.setColour (color::select.withAlpha (0.35f));
    for (float x = middle.x; x < middle.x + c.radius; x += 6.0f) g.fillRect (juce::Rectangle<float> (x, middle.y - 0.5f, 3.0f, 1.0f));

    if (! hasLabels) return;
    auto lines = getLocalBounds().reduced (10, 6);
    g.setColour (color::text2);
    drawText (g, "Microphone", TextStyle::small, lines.removeFromTop (14));
    g.setColour (color::text3);
    drawText (g, "right: mellow", TextStyle::small, lines.removeFromTop (14));
    drawText (g, "down: farther", TextStyle::small, lines.removeFromTop (14));
}

void AmpRig::draw (juce::Graphics& g)
{
    if (file.isWrong())
    {
        g.setColour (color::meterMid);
        drawText (g, "A built-in cabinet plays: " + file.text(), TextStyle::small, getLocalBounds().reduced (10, 5).removeFromBottom (14));
    }

    const auto c = cabinet();
    if (c.cones.empty()) return;

    if (loudness > 0.0f)
        for (auto cone : c.cones)
        {
            const auto disc = juce::Rectangle<float> (2.0f * c.radius, 2.0f * c.radius).withCentre (cone);
            g.setColour (device.color().withAlpha (0.42f * loudness));
            g.drawEllipse (disc.withSizeKeepingCentre (c.radius * (0.6f + 0.25f * loudness), c.radius * (0.6f + 0.25f * loudness)), 1.6f);
            g.setColour (device.color().withAlpha (0.16f * loudness));
            g.fillEllipse (disc.reduced (c.radius * 0.12f));
        }

    // Nearer to who looks at it, it is larger, and its shadow falls farther beside it.
    const float distance = value ("micDistance") * 0.01f, spread = value ("spread") * 0.01f, size = juce::jlimit (0.7f, 1.3f, (float) getHeight() / 200.0f) * (15.0f + 9.0f * distance);
    const auto at = microphone (c);
    const auto drawMicrophone = [&] (juce::Point<float> head, float side, float strength)
    {
        const auto body = juce::AffineTransform::rotation (side * 0.62f).translated (head);
        juce::Path handle, basket;
        handle.addQuadrilateral (-size * 0.34f, size * 0.30f, size * 0.34f, size * 0.30f, size * 0.24f, size * 2.5f, -size * 0.24f, size * 2.5f);
        basket.addEllipse (-size * 0.52f, -size * 0.52f, size * 1.04f, size * 1.04f);

        g.setColour (juce::Colours::black.withAlpha (0.38f * strength));
        const auto shadow = juce::AffineTransform::translation (-3.0f - 12.0f * distance, 4.0f + 10.0f * distance);
        g.fillPath (handle, body.followedBy (shadow));
        g.fillPath (basket, body.followedBy (shadow));

        const auto across = juce::Point<float> (1.0f, 0.0f).transformedBy (juce::AffineTransform::rotation (side * 0.62f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6d7073).withMultipliedAlpha (strength), head - across * (size * 0.34f), juce::Colour (0xff232527).withMultipliedAlpha (strength), head + across * (size * 0.34f), false));
        g.fillPath (handle, body);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe2e0da).withMultipliedAlpha (strength), head.translated (-size * 0.2f, -size * 0.25f), juce::Colour (0xff6f706f).withMultipliedAlpha (strength), head.translated (size * 0.45f, size * 0.45f), true));
        g.fillPath (basket, body);
        juce::Path ring;
        ring.addRectangle (-size * 0.50f, size * 0.24f, size, size * 0.16f);
        g.setColour (juce::Colour (0xff3a3c3e).withMultipliedAlpha (strength));
        g.fillPath (ring, body);
    };

    if (spread > 0.0f) drawMicrophone ({ 2.0f * c.cones.front().x - at.x - c.radius * 0.35f * spread, at.y }, 1.0f, 0.25f + 0.55f * spread);
    drawMicrophone (at, -1.0f, 1.0f);
}

void AmpRig::filesDropped (const juce::StringArray& files, int, int)
{
    isDropTarget = false;
    repaint();
    file.set (files[0]);
}

void AmpRig::paintOverChildren (juce::Graphics& g)
{
    if (isDropTarget) drawSolidRing (g, getLocalBounds().toFloat(), size::radiusSheet);
}
}
