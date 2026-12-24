#include "KitPads.h"
#include "model/MusicalKey.h"
#include "ui/theme/DeviceSurface.h"
#include "ui/theme/Icons.h"
#include "ui/theme/ImageCache.h"

namespace daw::ui
{
namespace kit = dsp::kit;

namespace
{
/** In the order of a drummer's hands: kicks and snares below, cymbals and percussion above. */
constexpr std::array<int, kit::numPads> places { 15, 16, 17, 18, 19, 9, 10, 11, 12, 13, 4, 6, 7, 8, 14, 0, 1, 2, 3, 5 };

/** A picture for each pad, on a grid of 24 units, in the order of the kit's table. */
constexpr std::array<const char*, kit::numPads> signs
{
    "M4 12a8 8 0 1 0 16 0a8 8 0 1 0 -16 0zM9.5 12a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0 -5 0z",
    "M4 12a8 8 0 1 0 16 0a8 8 0 1 0 -16 0zM10 9v6M14 9v6",
    "M4 8a8 3 0 1 0 16 0a8 3 0 1 0 -16 0zM4 8v7a8 3 0 0 0 16 0V8M7 13l2 4 2-4 2 4 2-4 2 4",
    "M4 8a8 3 0 1 0 16 0a8 3 0 1 0 -16 0zM4 8v7a8 3 0 0 0 16 0V8M7 13l2 4 2-4 2 4 2-4 2 4",
    "M4 14a8 3 0 1 0 16 0a8 3 0 1 0 -16 0zM4 14v4a8 3 0 0 0 16 0v-4M3 5l15 8",
    "M8 20 5 12l2-1 3 4V5l2 0 1 6 1-7 2 0 0 8 2-5 2 1-3 10-3 4z",
    "M3 9.5a9 2 0 0 1 18 0zM3 11.5a9 2 0 0 0 18 0zM12 4v3.5M12 13.5V22",
    "M3 6.5a9 2 0 0 1 18 0zM3 8.5a9 2 0 0 0 18 0zM12 10.5V18M6 21l12-3",
    "M3 7a9 2.4 0 0 1 18-2zM3 13a9 2 0 0 0 18 0zM12 15V22M12 8v5",
    "M5 7a7 2.6 0 1 0 14 0a7 2.6 0 1 0 -14 0zM5 7v10a7 2.6 0 0 0 14 0V7M8 19.5V22M16 19.5V22",
    "M5 7a7 2.6 0 1 0 14 0a7 2.6 0 1 0 -14 0zM5 7v10a7 2.6 0 0 0 14 0V7M8 19.5V22M16 19.5V22",
    "M5 7a7 2.6 0 1 0 14 0a7 2.6 0 1 0 -14 0zM5 7v10a7 2.6 0 0 0 14 0V7M8 19.5V22M16 19.5V22",
    "M2.5 11c4-6 14-9 18.5-6.5c0 4-11 9-18.5 6.5zM12 9v13M8 22h8",
    "M2.5 9a9.5 2.6 0 1 0 19 0a9.5 2.6 0 1 0 -19 0zM9.5 7.5a2.5 2 0 0 1 5 0M12 11.5V22M8 22h8",
    "M8 6a4 3 0 0 1 8 0v12a4 3 0 0 1 -8 0zM8 9h8M8 15h8M20 8v8M4 8v8",
    "M8 5h8l3 14H5zM10 5V2.5h4V5",
    "M2.5 9a4.5 1.8 0 1 0 9 0a4.5 1.8 0 1 0 -9 0zM2.5 9l1 8h7l1-8M12.5 9a4.5 1.8 0 1 0 9 0a4.5 1.8 0 1 0 -9 0zM12.5 9l1 8h7l1-8",
    "M6 5a6 2.2 0 1 0 12 0a6 2.2 0 1 0 -12 0zM6 5l2.5 15h7L18 5M7 10h10",
    "M6 5a6 2.2 0 1 0 12 0a6 2.2 0 1 0 -12 0zM6 5l2.5 15h7L18 5M7 10h10",
    "M4 17.5 18 5.5l1.5 2L5.5 19.5zM5.5 5.5l14 11-1.5 2-14-11z"
};
}

juce::Colour KitPads::colorOfChoke (int group)      { return group == 1 ? juce::Colour (0xff6fc3df) : juce::Colour (0xffd98be0); }
int KitPads::choke (int pad) const                  { return juce::roundToInt (device.value ((int) kit::of ((std::size_t) pad, kit::choke))); }

juce::Rectangle<int> KitPads::areaOf (int pad) const
{
    const int place = (int) (std::ranges::find (places, pad) - places.begin()), column = place % columns, row = place / columns;
    const auto at = [] (int length, int count, int i) { return margin + i * (length - 2 * margin + gap) / count; };
    return juce::Rectangle<int>::leftTopRightBottom (at (getWidth(), columns, column), at (getHeight(), rows, row), at (getWidth(), columns, column + 1) - gap, at (getHeight(), rows, row + 1) - gap);
}

int KitPads::padAt (juce::Point<int> p) const
{
    for (int i = 0; i < (int) kit::numPads; ++i) if (areaOf (i).contains (p)) return i;
    return -1;
}

void KitPads::refresh()
{
    DeviceDisplay::refresh();
    notes.update (device, secondsNow());

    std::array<float, kit::numPads> now {};
    std::array<int, 3> cutting {};                                  // the last drum of each group that was hit, plus one
    for (auto& n : notes.all())
    {
        const int pad = kit::padForKey (n.key);
        if (pad < 0) continue;
        const float bright = (0.35f + 0.65f * n.velocity) * juce::jmax (0.0f, 1.0f - (float) n.age / 0.45f);
        if (const int group = choke (pad); group > 0)
            if (const int before = std::exchange (cutting[(std::size_t) group], pad + 1); before > 0 && before != pad + 1) now[(std::size_t) before - 1] = 0.0f;
        now[(std::size_t) pad] = juce::jmax (now[(std::size_t) pad], bright);
    }

    for (int i = 0; i < (int) kit::numPads; ++i)
        if (std::exchange (lights[(std::size_t) i], now[(std::size_t) i]) != now[(std::size_t) i]) repaint (areaOf (i));
}

//==============================================================================
void KitPads::drawPad (juce::Graphics& g, int pad) const
{
    const auto area = areaOf (pad);
    const auto box = area.toFloat();
    drawRaised (g, box, { juce::Colour (0xff3a3c40), juce::Colour (0xff292b2e) }, size::radiusGroup);

    // The rubber is set in a little.
    const auto rubber = box.reduced (3.0f).withTrimmedBottom (1.0f);
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff2b2d30), rubber.getY(), juce::Colour (0xff35383b), rubber.getBottom()));
    g.fillRoundedRectangle (rubber, size::radiusItem);

    drawLabels (g, pad);
}

void KitPads::drawLabels (juce::Graphics& g, int pad) const
{
    const auto area = areaOf (pad), inner = area.reduced (9, 7);
    const bool isLarge = area.getHeight() > 70;
    g.setColour (device.color().withAlpha (0.85f));
    drawGlyph (g, signs[(std::size_t) pad], juce::Point<float> ((float) inner.getX() + (isLarge ? 10.0f : 7.0f), (float) inner.getY() + (isLarge ? 10.0f : 7.0f)), isLarge ? 20.0f : 14.0f, 1.8f);

    g.setColour (color::text2);
    drawText (g, pitchName (kit::pads[pad].key), TextStyle::small, inner.withHeight (14), juce::Justification::centredRight);

    if (const int group = choke (pad); group > 0)
    {
        const auto mark = juce::Rectangle<int> (14, 14).withPosition (inner.getRight() - (isLarge ? 14 : 42), inner.getY() + (isLarge ? 17 : 0));
        fillRounded (g, mark.toFloat(), colorOfChoke (group), size::radiusNote);
        g.setColour (color::ink);
        drawText (g, juce::String (group), TextStyle::smallStrong, mark, juce::Justification::centred);
    }

    // Below, the name and how loud the drum is.
    const auto& info = device.info ((int) kit::of ((std::size_t) pad, kit::level));
    const float level = device.value ((int) kit::of ((std::size_t) pad, kit::level)), share = juce::jlimit (0.0f, 1.0f, (level - info.min) / (info.max - info.min));
    const auto bar = juce::Rectangle<float> ((float) inner.getX(), (float) inner.getBottom() - 3.0f, (float) inner.getWidth(), 3.0f);
    fillRounded (g, bar, juce::Colours::black.withAlpha (0.45f), 1.5f);
    fillRounded (g, bar.withWidth (juce::jmax (3.0f, bar.getWidth() * share)), device.color().withAlpha (0.75f), 1.5f);
    g.setColour (color::text);
    drawText (g, nameOf (pad), isLarge ? TextStyle::strong : TextStyle::smallStrong, inner.withTrimmedBottom (6).removeFromBottom (15));
}

void KitPads::drawShape (juce::Graphics& g)
{
    for (int i = 0; i < (int) kit::numPads; ++i) drawPad (g, i);
}

void KitPads::draw (juce::Graphics& g)
{
    for (int i = 0; i < (int) kit::numPads; ++i) within (g, areaOf (i).toFloat(), [&] { drawState (g, i); });
}

/** What changes while one plays: its light, and whether it is chosen. */
void KitPads::drawState (juce::Graphics& g, int pad) const
{
    const auto box = areaOf (pad).toFloat();

    if (const float bright = lights[(std::size_t) pad]; bright > 0.0f)
    {
        const auto rubber = box.reduced (3.0f).withTrimmedBottom (1.0f);
        const auto light = device.color().interpolatedWith (juce::Colours::white, 0.25f);

        // In steps that can't be seen, because a round light takes longer to draw than to copy.
        const auto step = (juce::uint32) juce::roundToInt (bright * 24.0f);
        const float strength = (float) step / 24.0f;
        drawCached (g, PixelGrid (g), ImageCache::Kind::glow, rubber, { light.getARGB(), step }, [&] (juce::Graphics& to, juce::Rectangle<float> r)
        {
            to.setGradientFill ({ light.withAlpha (0.55f * strength), r.getCentre(), light.withAlpha (0.22f * strength), r.getTopLeft(), true });
            to.fillRoundedRectangle (r, size::radiusItem);
        });
        drawLabels (g, pad);
    }
    else if (pad == hovered)
    {
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRoundedRectangle (box, size::radiusGroup);
    }

    // The one whose settings are shown, and those that it cuts off.
    if (pad == shown)                                               drawSolidRing (g, box, size::radiusGroup, device.color());
    else if (const int group = choke (shown); group > 0 && choke (pad) == group) drawSolidRing (g, box, size::radiusGroup, colorOfChoke (group).withAlpha (0.55f));
}

//==============================================================================
void KitPads::mouseMove (const juce::MouseEvent& e)
{
    const int now = padAt (e.getPosition()), before = std::exchange (hovered, now);
    if (now == before) return;
    for (int pad : { before, now }) if (pad >= 0) repaint (areaOf (pad));
    setMouseCursor (now >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void KitPads::mouseExit (const juce::MouseEvent&)
{
    if (const int before = std::exchange (hovered, -1); before >= 0) repaint (areaOf (before));
}

void KitPads::press (const juce::MouseEvent& e)
{
    const int pad = padAt (e.getPosition());
    if (pad < 0) return;

    const auto area = areaOf (pad);
    if (! e.mods.isPopupMenu()) player.play (kit::pads[pad].key, juce::jlimit (30, 127, 127 - (e.y - area.getY()) * 97 / area.getHeight()));

    if (std::exchange (shown, pad) == pad) return;
    repaint();
    if (onChoose != nullptr) onChoose (pad);
}

Hint KitPads::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int pad = padAt (p);
    if (pad < 0) return {};
    const int group = choke (pad);
    return { nameOf (pad) + ", " + pitchName (kit::pads[pad].key) + (group > 0 ? ", choke " + juce::String (group) : juce::String()), { { "Click", "Play and edit" }, { "Near the top", "Louder" } } };
}
}
