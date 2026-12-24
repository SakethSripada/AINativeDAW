#include "ParameterTiles.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
ParameterTiles::ParameterTiles (ShownDevice& d, std::string_view parameter, int c, Picture p) : ParameterControl (d, parameter, {}), columns (c), picture (std::move (p))
{
    setTitle (toJuce (info().name));
    setTooltip (toJuce (info().name) + "\n" + toJuce (info().description) + " In commands: " + toJuce (id) + ".");
    refresh();
}

void ParameterTiles::refresh()
{
    if (const int now = juce::roundToInt (value()); std::exchange (shown, now) != now) repaint();
}

juce::Rectangle<int> ParameterTiles::tile (int choice) const
{
    const int rows = ((int) info().choices.size() + columns - 1) / columns, column = choice % columns, row = choice / columns;
    const int across = getWidth() + gapBetween, down = getHeight() + gapBetween;
    return juce::Rectangle<int>::leftTopRightBottom (column * across / columns, row * down / rows, (column + 1) * across / columns - gapBetween, (row + 1) * down / rows - gapBetween);
}

int ParameterTiles::tileAt (juce::Point<int> p) const
{
    for (int i = 0; i < (int) info().choices.size(); ++i) if (tile (i).contains (p)) return i;
    return -1;
}

void ParameterTiles::paint (juce::Graphics& g)
{
    static const Shade resting { juce::Colour (0xff3b3f44), juce::Colour (0xff33373b) };

    for (int i = 0; i < (int) info().choices.size(); ++i)
    {
        const auto area = tile (i);
        const bool isChosen = i == shown;
        drawRaised (g, area.toFloat(), isChosen ? (isEnabled() ? device.look().face() : Shade (color::onButOff (device.color()))) : i == hovered && isEnabled() ? shade::faceHover : resting, size::radiusGroup);

        g.setColour (isChosen ? color::ink : ! isEnabled() ? color::textOff : i == hovered ? color::text : color::text2);
        const auto name = toJuce (info().choices[(std::size_t) i]);
        if (area.getWidth() * 2 > area.getHeight() * 3)
        {
            // A wide tile has the name beside the picture.
            picture (g, i, { (float) area.getX() + 28.0f, (float) area.getCentreY() });
            drawText (g, name, isChosen ? TextStyle::strong : TextStyle::body, area.withTrimmedLeft (56).withTrimmedRight (4));
            continue;
        }
        picture (g, i, { (float) area.getCentreX(), (float) area.getY() + (float) area.getHeight() * 0.38f });
        drawText (g, name, isChosen ? TextStyle::smallStrong : TextStyle::small, area.withTrimmedTop (area.getHeight() - 19).withHeight (15).reduced (2, 0), juce::Justification::centred);
    }
}

void ParameterTiles::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return showMenu ({});
    if (const int choice = tileAt (e.getPosition()); isEnabled() && choice >= 0 && choice != shown) device.set (id, choice);
}

void ParameterTiles::mouseMove (const juce::MouseEvent& e)
{
    if (const int now = tileAt (e.getPosition()); std::exchange (hovered, now) != now) repaint();
}
}
