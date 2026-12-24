#include "PlaceList.h"
#include "ui/controls/Button.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
namespace
{
constexpr int usualRow = 28, smallestRow = 22, groupGap = 9;
}

void PlaceList::setEntries (std::vector<Entry> e)
{
    all = std::move (e);
    repaint();
}

void PlaceList::setChosen (const std::string& id)
{
    if (current == id) return;          // which may be the same text, not only the same words
    current = id;
    repaint();
}

/** All of them are in sight, however low the window is. */
int PlaceList::rowHeight() const
{
    const int gaps = (int) std::ranges::count_if (all, &Entry::startsGroup) * groupGap;
    return juce::jlimit (smallestRow, usualRow, (getHeight() - gaps) / juce::jmax (1, (int) all.size()));
}

juce::Rectangle<int> PlaceList::areaOf (int index) const
{
    int y = 0;
    for (int i = 0; i <= index && i < (int) all.size(); ++i)
    {
        if (all[(std::size_t) i].startsGroup) y += groupGap;
        if (i < index) y += rowHeight();
    }

    return { 0, y, getWidth(), rowHeight() };
}

int PlaceList::at (int y) const
{
    for (int i = 0; i < (int) all.size(); ++i) if (const auto area = areaOf (i); y >= area.getY() && y < area.getBottom()) return i;
    return -1;
}

void PlaceList::mouseDown (const juce::MouseEvent& e)
{
    if (const int i = at (e.y); i >= 0) choose (std::string (all[(std::size_t) i].id));
}

bool PlaceList::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::rightKey || key == juce::KeyPress::returnKey) { if (onLeave) onLeave(); return true; }
    const int by = key == juce::KeyPress::upKey ? -1 : key == juce::KeyPress::downKey ? 1 : 0;
    if (by == 0) return false;
    const auto now = std::ranges::find (all, current, &Entry::id);
    const int next = now == all.end() ? 0 : (int) (now - all.begin()) + by;
    if (next >= 0 && next < (int) all.size()) choose (std::string (all[(std::size_t) next].id));
    return true;
}

void PlaceList::paint (juce::Graphics& g)
{
    for (int i = 0; i < (int) all.size(); ++i)
    {
        const auto& e = all[(std::size_t) i];
        const auto plate = areaOf (i).withTrimmedBottom (1);
        const bool isChosen = e.id == current;
        if (e.startsGroup) drawGroove (g, plate.withHeight (1).translated (0, -groupGap / 2), 6, 6);
        if (isChosen) drawRaised (g, plate.toFloat(), shade::row, size::radiusControl);
        else if (i == hovered) fillRounded (g, plate.toFloat(), color::control.withAlpha (0.5f), size::radiusControl);
        if (isChosen && hasKeyboardFocus (true)) drawFocusRing (g, *this, plate.toFloat());

        auto area = plate.reduced (8, 0);
        g.setColour (e.color);
        drawIcon (g, e.icon, area.removeFromLeft (18).toFloat(), 15.0f);
        area.removeFromLeft (8);

        if (e.count >= 0)
        {
            g.setColour (color::text3);
            drawText (g, juce::String (e.count), TextStyle::small, area.removeFromRight (34), juce::Justification::centredRight);
        }

        g.setColour (isChosen ? color::text : color::text2);
        drawText (g, e.name, isChosen ? TextStyle::strong : TextStyle::body, area);
    }
}

Hint PlaceList::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int i = at (p.y);
    return i >= 0 ? Hint { all[(std::size_t) i].name, { { "Click", "Show" } } } : Hint();
}
}
