#include "TimeGateView.h"
#include "dsp/devices/timegate/TimeGateDevice.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace timegate = dsp::timegate;

namespace
{
const timegate::Pattern* patternIn (ShownDevice& device, int slot)
{
    const auto* gate = device.processor<dsp::TimeGateDevice>();
    return gate != nullptr ? gate->patterns()[(std::size_t) juce::jlimit (0, (int) timegate::numSlots - 1, slot)].get() : nullptr;
}

/** The volume curve as an area. */
juce::Path volumePath (const timegate::Pattern& pattern, juce::Rectangle<float> area)
{
    juce::Path path;
    path.startNewSubPath (area.getBottomLeft());
    for (float x = 0.0f; x < area.getWidth() + 1.0f; x += 1.0f)
    {
        const float place = juce::jmin (0.9999f, x / area.getWidth());
        path.lineTo (area.getX() + place * area.getWidth(), area.getBottom() - area.getHeight() * (float) pattern.volume.at (place).value);
    }

    path.lineTo (area.getBottomRight());
    path.closeSubPath();
    return path;
}

/** Fades to the bottom, like the area below any other curve. */
void fillVolume (juce::Graphics& g, const timegate::Pattern& pattern, juce::Rectangle<float> area, juce::Colour c, float alpha)
{
    g.setGradientFill (juce::ColourGradient::vertical (c.withAlpha (alpha), area.getY(), c.withAlpha (alpha * 0.2f), area.getBottom()));
    g.fillPath (volumePath (pattern, area));
}

bool isAlwaysOpen (const timegate::Pattern& pattern)
{
    for (int i = 0; i < 64; ++i) if (pattern.volume.at (i / 64.0).value < 0.999) return false;
    return true;
}

/** Where in the pattern the sound that is heard comes from. A diagonal is normal speed, level
    stands still, and falling plays backwards. */
juce::Path timePath (const timegate::Pattern& pattern, juce::Rectangle<float> area)
{
    juce::Path path;
    int piece = -1;

    for (float x = 0.0f; x <= area.getWidth(); x += 1.0f)
    {
        const double position = x / area.getWidth();
        const auto delay = pattern.time.at (juce::jmin (position, 0.9999));
        const float heard = (float) (position - delay.value);
        const juce::Point<float> p { area.getX() + x, area.getBottom() - area.getHeight() * (heard - std::floor (heard)) };
        if (delay.piece != std::exchange (piece, delay.piece) || heard - std::floor (heard) < 0.002f) path.startNewSubPath (p);
        else                                                                                          path.lineTo (p);
    }

    return path;
}
}

void GatePattern::refresh()
{
    DeviceDisplay::refresh();

    const auto& transport = device.workspace.transport;
    const double beats = timegate::lengthBeats[device.choice ("length")];
    const float now = transport.isPlaying() ? (float) std::fmod (juce::jmax (0.0, notation::toBeats (transport.position())) / beats, 1.0) : -1.0f;
    if (now == playhead) return;
    for (float at : { playhead, now }) if (at >= 0.0f) repaint (juce::roundToInt (at * (float) getWidth()) - 2, 0, 4, getHeight());
    playhead = now;
}

void GatePattern::draw (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().withTrimmedTop (18.0f).withTrimmedBottom (2.0f);

    const PixelGrid grid (g);
    for (int i = 1; i < 16; ++i)
    {
        g.setColour (i % 4 == 0 ? colour::line : colour::lineBar);
        g.fillRect (grid.down (area.getWidth() * (float) i / 16.0f, area.getY(), area.getHeight()));
    }

    const int slot = juce::roundToInt (value ("pattern")) - 1;
    const auto* pattern = patternIn (device, slot);
    if (pattern == nullptr) return;

    fillVolume (g, *pattern, area, device.colour(), 0.5f * (0.3f + 0.7f * value ("volumeMix") * 0.01f));
    g.setColour (colour::on.withAlpha (0.3f + 0.7f * value ("timeMix") * 0.01f));
    g.strokePath (timePath (*pattern, area), juce::PathStrokeType (1.5f));

    g.setColour (colour::text);
    drawText (g, juce::String (slot + 1) + "  " + toJuce (pattern->name), TextStyle::strong, { 6, 1, getWidth() - 130, 17 });
    g.setColour (colour::text3);
    drawText (g, "Line: time   Area: volume", TextStyle::small, { getWidth() - 140, 1, 136, 17 }, juce::Justification::centredRight);

    if (playhead < 0.0f) return;
    g.setColour (colour::select);
    g.fillRect (playhead * (float) getWidth() - 0.5f, area.getY(), 1.0f, area.getHeight());
}

//==============================================================================
juce::Rectangle<int> GatePatternList::cell (int slot) const
{
    // Inside the edge of the group and its line of light, with a pixel between them.
    const auto edge = [] (int i, int count, int length) { return 2 + i * (length - 3) / count; };
    const int column = slot % columns, row = slot / columns;
    return juce::Rectangle<int>::leftTopRightBottom (edge (column, columns, getWidth()), edge (row, rows, getHeight() - 1),
                                                     edge (column + 1, columns, getWidth()) - 1, edge (row + 1, rows, getHeight() - 1) - 1);
}

int GatePatternList::slotAt (juce::Point<int> p) const
{
    for (int slot = 0; slot < (int) timegate::numSlots; ++slot) if (cell (slot).contains (p)) return slot;
    return -1;
}

void GatePatternList::refresh()
{
    if (const int now = juce::roundToInt (device.value ("pattern")) - 1; std::exchange (shown, now) != now) repaint();
}

void GatePatternList::paint (juce::Graphics& g)
{
    g.fillAll (colour::panel);
    drawSunk (g, getLocalBounds().toFloat(), size::radiusControl);

    for (int slot = 0; slot < (int) timegate::numSlots; ++slot)
    {
        const auto box = cell (slot).toFloat();
        if (! g.clipRegionIntersects (cell (slot))) continue;
        const bool isCurrent = slot == shown;
        if (isCurrent)              drawRaised (g, box, shade::face, size::radiusControl);
        else if (slot == hovered)   fillRounded (g, box, colour::control, size::radiusControl);

        if (const auto* pattern = patternIn (device, slot))
        {
            // Most patterns leave the volume alone, so that is a faint ground for the curve.
            const auto inside = box.withTrimmedBottom (1.0f).reduced (3.0f);
            if (isAlwaysOpen (*pattern))
                fillRounded (g, inside, device.colour().withAlpha (isCurrent ? 0.25f : 0.10f), size::radiusNote);
            else
            {
                const juce::Graphics::ScopedSaveState state (g);
                juce::Path shape;
                shape.addRoundedRectangle (inside, size::radiusNote);
                g.reduceClipRegion (shape);
                fillVolume (g, *pattern, inside, device.colour(), isCurrent ? 0.9f : 0.5f);
            }

            g.setColour (isCurrent ? colour::on : colour::text2);
            g.strokePath (timePath (*pattern, inside.reduced (2.0f)), juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
}

void GatePatternList::setHovered (int slot)
{
    if (std::exchange (hovered, slot) != slot) repaint();
}

void GatePatternList::mouseDown (const juce::MouseEvent& e)
{
    if (const int slot = slotAt (e.getPosition()); slot >= 0 && slot != shown) device.set ("pattern", slot + 1.0);
}

Hint GatePatternList::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int slot = slotAt (p);
    const auto* pattern = slot >= 0 ? patternIn (device, slot) : nullptr;
    if (pattern == nullptr) return {};
    return { "Pattern " + juce::String (slot + 1) + ", " + toJuce (pattern->name), { { "Click", "Play it" } } };
}

//==============================================================================
TimeGateView::TimeGateView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (pattern);
    addAndMakeVisible (list);
    addChoice ("length", "Length");
    addChoice ("speed", "Speed");
    addChoice ("quantise", "Change on");
    addSwitch ("noteControl", "Notes choose patterns");
    addKnobs ({ { "timeMix", "Time" }, { "volumeMix", "Volume" }, { "fade", "Fade" }, { "smooth", "Smooth" }, { "lowCut", "Low cut" }, { "highCut", "High cut" }, { "mix", "Mix" }, { "output", "Output" } });
}

void TimeGateView::refresh()
{
    DeviceView::refresh();
    pattern.refresh();
    list.refresh();
}

void TimeGateView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (290);
    area.removeFromRight (columnGap);

    auto choices = area.removeFromTop (size::controlHeight);
    place ("length", choices.removeFromLeft (124));
    choices.removeFromLeft (10);
    place ("speed", choices.removeFromLeft (100));
    choices.removeFromLeft (10);
    place ("quantise", choices);
    area.removeFromTop (6);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "timeMix", "volumeMix", "fade", "smooth", "lowCut", "highCut", "mix", "output" });
    area.removeFromBottom (8);
    pattern.setBounds (area);

    place ("noteControl", right.removeFromTop (size::controlHeight).withWidth (150));
    right.removeFromTop (6);
    list.setBounds (right);
}
}
