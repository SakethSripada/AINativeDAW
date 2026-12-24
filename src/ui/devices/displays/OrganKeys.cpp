#include "OrganKeys.h"
#include "model/MusicalKey.h"
#include "ui/theme/DeviceSurface.h"

namespace daw::ui
{
OrganKeys::OrganKeys (ShownDevice& d) : DeviceDisplay (d)
{
    keepLayers (0.08f);
    rows[pedal].first = 12;  rows[pedal].last = 35;
    rows[lower].first = 36;  rows[lower].last = 71;
    rows[upper].first = 72;  rows[upper].last = 107;
}

void OrganKeys::resized()
{
    DeviceDisplay::resized();
    auto area = getLocalBounds().toFloat().reduced (12.0f, 10.0f);
    const float gap = 7.0f, height = (area.getHeight() - 2.0f * gap - 10.0f) / 3.0f;
    bench = area.removeFromTop (2.0f * height + gap + 6.0f);
    auto inner = bench.reduced (22.0f, 3.0f).withTrimmedLeft (44.0f);
    rows[upper].area = inner.removeFromTop (height);
    inner.removeFromTop (gap);
    rows[lower].area = inner.removeFromTop (height);
    area.removeFromTop (gap);
    rows[pedal].area = area.withSizeKeepingCentre (area.getWidth() * 0.62f, area.getHeight());
}

juce::Rectangle<float> OrganKeys::areaOf (int key) const
{
    for (auto& row : rows) if (row.contains (key)) return row.areaOf (key);
    return {};
}

std::optional<int> OrganKeys::keyAt (juce::Point<float> p) const
{
    for (auto& row : rows) if (const auto key = row.keyAt (p)) return key;
    return {};
}

void OrganKeys::refresh()
{
    DeviceDisplay::refresh();
    notes.update (device, secondsNow());

    std::vector<int> now;
    for (auto& n : notes.all()) if (n.isHeld) now.push_back (n.key);
    std::ranges::sort (now);
    if (now == down) return;
    for (auto* list : { &down, &now }) for (int key : *list) repaint (areaOf (key).expanded (2.0f, 3.0f).getSmallestIntegerContainer());
    down = std::move (now);
}

/** Long for the white keys, short and set back for the black. */
juce::Path OrganKeys::pedalOf (int key) const
{
    const auto r = areaOf (key);
    juce::Path path;
    path.addRoundedRectangle (KeyRow::isBlack (key) ? r.reduced (r.getWidth() * 0.12f, 0.0f) : r.reduced (r.getWidth() * 0.27f, 0.0f), 2.5f);
    return path;
}

void OrganKeys::drawGround (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff6b4430), bench.getY(), juce::Colour (0xff3d261b), bench.getBottom()));
    g.fillRoundedRectangle (bench, 5.0f);
    g.setColour (juce::Colours::white.withAlpha (0.15f));
    g.fillRect (bench.reduced (5.0f, 0.0f).withHeight (1.0f));

    const std::array<const char*, 3> names { "Upper", "Lower", "Pedal" };
    for (auto row : { upper, lower, pedal })
    {
        const auto& r = rows[(std::size_t) row];
        g.setColour (row == pedal ? color::text2 : juce::Colour (0xffe9d9c8));
        const int right = juce::roundToInt (r.area.getX()) - 8;
        drawText (g, names[(std::size_t) row], TextStyle::small, { right - 50, juce::roundToInt (r.area.getCentreY()) - 7, 50, 14 }, juce::Justification::centredRight);
        if (row == pedal) continue;
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRect (r.area.expanded (2.0f, 2.0f));
        r.draw (g);
    }

    for (bool black : { false, true })
        for (int key = rows[pedal].first; key <= rows[pedal].last; ++key)
        {
            if (KeyRow::isBlack (key) != black) continue;
            const auto r = areaOf (key);
            const auto tint = black ? juce::Colour (0xff2c2320) : juce::Colour (0xff9a6b4a);
            g.setGradientFill (juce::ColourGradient::vertical (tint.brighter (0.15f), r.getY(), tint.darker (0.5f), r.getBottom()));
            g.fillPath (pedalOf (key));
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.strokePath (pedalOf (key), juce::PathStrokeType (0.8f));
        }
}

void OrganKeys::draw (juce::Graphics& g)
{
    for (int key : down)
    {
        if (rows[pedal].contains (key))
        {
            g.setColour (device.color());
            g.fillPath (pedalOf (key));
        }
        else for (auto row : { upper, lower }) if (rows[(std::size_t) row].contains (key)) rows[(std::size_t) row].drawPressed (g, key, device.color());
    }
}

void OrganKeys::mouseDown (const juce::MouseEvent& e)
{
    if (const auto key = keyAt (e.position); key && ! e.mods.isPopupMenu()) player.play (*key, 100);
}

void OrganKeys::mouseDrag (const juce::MouseEvent& e)
{
    if (const auto key = keyAt (e.position); key && player.key()) player.play (*key, 100);
}

Hint OrganKeys::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (const auto key = keyAt (p.toFloat())) return { pitchName (*key), { { "Click", "Play" } } };
    return {};
}
}
