#include "TabStrip.h"

namespace daw::ui
{
namespace
{
constexpr int padding = 12, iconSize = 14, between = 6, moreWidth = 24;
}

TabStrip::TabStrip (std::vector<Tab> t) : tabs (std::move (t)), places (tabs.size())
{
    setOpaque (true);
    addChildComponent (more);
    more.setMenu ([this] { return menu(); });
}

int TabStrip::widthOf (const Tab& t, bool withShortcut)
{
    const int words = juce::roundToInt (textWidth (t.label, TextStyle::strong)) + (withShortcut ? between + juce::roundToInt (textWidth (t.shortcut, TextStyle::small)) : 0);
    return padding + iconSize + between + words + padding;
}

int TabStrip::idealWidth() const
{
    int width = 0;
    for (auto& t : tabs) width += widthOf (t, true);
    return width;
}

void TabStrip::resized()
{
    showsShortcuts = idealWidth() <= getWidth();
    int all = 0;
    for (auto& t : tabs) all += widthOf (t, showsShortcuts);
    const bool needsMenu = all > getWidth();

    // Room for the selected one is kept until its turn comes.
    int room = getWidth() - (needsMenu ? moreWidth + size::gap : 0), x = 0;
    if (selected >= 0) room -= widthOf (tabs[(std::size_t) selected], showsShortcuts);
    bool isFull = false;

    for (int i = 0; i < (int) tabs.size(); ++i)
    {
        const int width = widthOf (tabs[(std::size_t) i], showsShortcuts);
        isFull = isFull || (i != selected && width > room);
        places[(std::size_t) i] = {};
        if (isFull && i != selected) continue;
        if (i != selected) room -= width;
        places[(std::size_t) i] = { x, 0, width, getHeight() };
        x += width;
    }

    more.setVisible (needsMenu);
    more.setBounds (juce::Rectangle<int> (x + size::gap, 0, moreWidth, getHeight()).withSizeKeepingCentre (moreWidth, size::controlHeight));
    repaint();
}

int TabStrip::tabAt (int x) const
{
    for (int i = 0; i < (int) places.size(); ++i) if (x >= places[(std::size_t) i].getX() && x < places[(std::size_t) i].getRight()) return i;
    return -1;
}

void TabStrip::setLabel (int i, juce::String label)
{
    tabs[(std::size_t) i].label = std::move (label);
    resized();
}

void TabStrip::setSelected (int i)          { if (std::exchange (selected, i) != i) resized(); }
void TabStrip::setPaneHasFocus (bool f)     { if (std::exchange (hasFocus, f) != f) repaint(); }

juce::PopupMenu TabStrip::menu()
{
    juce::PopupMenu result;
    for (int i = 0; i < (int) tabs.size(); ++i)
    {
        if (! isInMenu (i)) continue;
        juce::PopupMenu::Item row (tabs[(std::size_t) i].label);
        row.shortcutKeyDescription = tabs[(std::size_t) i].shortcut;
        row.setAction ([safe = juce::Component::SafePointer (this), i] { if (safe != nullptr && safe->onChange) safe->onChange (i); });
        result.addItem (std::move (row));
    }
    return result;
}

void TabStrip::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);

    for (int i = 0; i < (int) tabs.size(); ++i)
    {
        if (isInMenu (i)) continue;
        const auto& t = tabs[(std::size_t) i];
        auto cell = places[(std::size_t) i];

        if (i == selected)
        {
            fillRounded (g, cell.toFloat(), color::raised, size::radiusSheet, topCorners);
            if (hasFocus) drawPill (g, juce::Rectangle<int> (cell.getX() + padding, cell.getBottom() - 5, iconSize, 2).toFloat(), color::on);
        }

        cell.reduce (padding, 0);
        g.setColour (i == selected || i == hovered ? color::text : color::text2);
        drawIcon (g, t.icon, cell.removeFromLeft (iconSize).toFloat(), (float) iconSize);
        cell.removeFromLeft (between);
        const auto style = i == selected ? TextStyle::strong : TextStyle::body;
        drawText (g, t.label, style, cell);
        if (! showsShortcuts) continue;
        cell.removeFromLeft (juce::roundToInt (textWidth (t.label, style)) + between);
        g.setColour (color::text3);
        drawText (g, t.shortcut, TextStyle::small, cell);
    }
}

void TabStrip::mouseDown (const juce::MouseEvent& e)
{
    if (const int i = tabAt (e.x); i >= 0 && onChange) onChange (i);
}

void TabStrip::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (const int i = tabAt (e.x); i >= 0 && onDoubleClick) onDoubleClick (i);
}

void TabStrip::mouseMove (const juce::MouseEvent& e)
{
    if (const int i = tabAt (e.x); std::exchange (hovered, i) != i) repaint();
}

Hint TabStrip::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int i = tabAt (p.x);
    if (i < 0) return { getTitle(), {} };
    const auto& t = tabs[(std::size_t) i];
    return { t.label, { { "Click", "Show" }, { "Double click", "Maximize" }, { t.shortcut, "Shortcut" } } };
}
}
