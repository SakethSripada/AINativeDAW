#include "ChoiceGrid.h"
#include "ui/controls/Button.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
ChoiceGrid::ChoiceGrid (ShownDevice& d, std::string_view name, std::vector<Row> r) : ParameterControl (d, name, {}), rows (std::move (r))
{
    setTitle (toJuce (info().name));
    setWantsKeyboardFocus (true);
    shown = juce::roundToInt (value());
    for (auto& row : rows) if (row.heading.isNotEmpty()) headingWidth = juce::jmax (headingWidth, juce::roundToInt (textWidth (row.heading, TextStyle::small)) + 10);
}

/** Counted from the start of the row, so that what doesn't divide is spread. */
juce::Rectangle<int> ChoiceGrid::areaOf (std::size_t row, std::size_t cell) const
{
    constexpr int gap = 2;
    const int left = rows[row].heading.isNotEmpty() ? headingWidth : 0, count = (int) rows[row].cells.size(), step = getWidth() - left + gap;
    const int from = left + (int) cell * step / count, to = left + ((int) cell + 1) * step / count - gap;
    return { from, (int) row * (height + rowGap), to - from, height };
}

juce::Rectangle<int> ChoiceGrid::areaOf (int choice) const
{
    for (std::size_t r = 0; r < rows.size(); ++r)
        for (std::size_t c = 0; c < rows[r].cells.size(); ++c)
            if (holds (rows[r].cells[c], choice)) return areaOf (r, c);
    return {};
}

int ChoiceGrid::choiceAt (juce::Point<int> p) const
{
    for (auto& row : rows) for (auto& cell : row.cells) if (areaOf (cell.choice).contains (p)) return cell.choice;
    return -1;
}

void ChoiceGrid::refresh()
{
    if (const int now = juce::roundToInt (value()); std::exchange (shown, now) != now) repaint();
}

void ChoiceGrid::paint (juce::Graphics& g)
{
    for (std::size_t r = 0; r < rows.size(); ++r)
    {
        g.setColour (isEnabled() ? color::text2 : color::textOff);
        if (rows[r].heading.isNotEmpty()) drawText (g, rows[r].heading, TextStyle::small, { 0, (int) r * (height + rowGap), headingWidth - 4, height });

        for (std::size_t c = 0; c < rows[r].cells.size(); ++c)
        {
            const auto& cell = rows[r].cells[c];
            const auto area = areaOf (r, c);
            const bool isChosen = holds (cell, shown);
            if (isChosen) drawRaised (g, area.toFloat(), isEnabled() ? device.look().face() : shade::faceOff, size::radiusItem);
            else          drawSunk (g, area.toFloat(), size::radiusItem, cell.choice == hovered ? color::wellHover : color::well);
            g.setColour (! isEnabled() ? color::textOff : isChosen ? color::ink : cell.choice == hovered ? color::text : color::text2);
            auto words = area.reduced (4, 0);
            if (cell.glyph != nullptr && height > 2 * rowHeight - 8)
            {
                words = words.removeFromBottom (20);
                const float room = (float) (height - 20);
                drawGlyph (g, cell.glyph, { (float) area.getCentreX(), (float) area.getY() + 0.5f * room + 2.0f }, juce::jmin (26.0f, room - 6.0f), 1.7f);
            }
            drawText (g, cell.label, isChosen ? TextStyle::smallStrong : TextStyle::small, words, juce::Justification::centred);
        }
    }

    drawFocusRing (g, *this, getLocalBounds().toFloat());
}

void ChoiceGrid::mouseMove (const juce::MouseEvent& e)
{
    if (const int now = choiceAt (e.getPosition()); std::exchange (hovered, now) != now) repaint();
}

void ChoiceGrid::mouseExit (const juce::MouseEvent&)
{
    if (std::exchange (hovered, -1) != -1) repaint();
}

void ChoiceGrid::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled()) return;
    if (e.mods.isPopupMenu()) return showMenu ({});
    const int choice = choiceAt (e.getPosition());
    if (choice >= 0 && areaOf (choice) != areaOf (juce::roundToInt (value()))) device.set (id, choice);
}

bool ChoiceGrid::keyPressed (const juce::KeyPress& key)
{
    const int way = key == juce::KeyPress::rightKey || key == juce::KeyPress::downKey ? 1 : key == juce::KeyPress::leftKey || key == juce::KeyPress::upKey ? -1 : 0;
    if (way == 0 || ! isEnabled()) return false;
    const int now = juce::roundToInt (value()), next = juce::jlimit (0, (int) info().choices.size() - 1, now + way);
    if (next != now) device.set (id, next);
    return true;
}

Hint ChoiceGrid::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int choice = choiceAt (p);
    return { choice >= 0 ? toJuce (info().choices[(std::size_t) (areaOf (choice) == areaOf (shown) ? shown : choice)]) : toJuce (info().name), { { "Click", "Choose" }, { "Right click", "Menu" } } };
}
}
