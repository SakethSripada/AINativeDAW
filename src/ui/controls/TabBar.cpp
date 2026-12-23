#include "TabBar.h"

namespace daw::ui
{
TabBar::TabBar (std::vector<Tab> t) : tabs (std::move (t))      { setOpaque (true); }

int TabBar::widthOf (const Tab& t) const
{
    return 12 + 14 + 6 + juce::roundToInt (textWidth (t.label, TextStyle::strong)) + 6 + juce::roundToInt (textWidth (t.shortcut, TextStyle::small)) + 12;
}

int TabBar::idealWidth() const
{
    int width = 0;
    for (auto& t : tabs) width += widthOf (t);
    return width;
}

int TabBar::tabAt (int x) const
{
    int right = 0;
    for (int i = 0; i < (int) tabs.size(); ++i)
        if (right += widthOf (tabs[(std::size_t) i]); x < right)
            return i;
    return -1;
}

void TabBar::setLabel (int i, juce::String label)
{
    tabs[(std::size_t) i].label = std::move (label);
    repaint();
}

void TabBar::setSelected (int i)            { if (std::exchange (selected, i) != i) repaint(); }
void TabBar::setPaneHasFocus (bool f)       { if (std::exchange (hasFocus, f) != f) repaint(); }

void TabBar::paint (juce::Graphics& g)
{
    g.fillAll (colour::panel);
    g.setColour (colour::edge);
    g.fillRect (getLocalBounds().removeFromBottom (1));
    auto rest = getLocalBounds();

    for (int i = 0; i < (int) tabs.size(); ++i)
    {
        const auto& t = tabs[(std::size_t) i];
        auto cell = rest.removeFromLeft (widthOf (t));

        if (i == selected)
        {
            g.setColour (colour::raised);
            g.fillRect (cell);
            g.setColour (hasFocus ? colour::on : colour::outlineHover);
            g.fillRect (cell.withHeight (2));
        }

        cell.reduce (12, 0);
        g.setColour (i == selected || i == hovered ? colour::text : colour::text2);
        drawIcon (g, t.icon, cell.removeFromLeft (14).toFloat(), 14.0f);
        cell.removeFromLeft (6);
        const auto style = i == selected ? TextStyle::strong : TextStyle::body;
        drawText (g, t.label, style, cell);
        cell.removeFromLeft (juce::roundToInt (textWidth (t.label, style)) + 6);
        g.setColour (colour::text3);
        drawText (g, t.shortcut, TextStyle::small, cell);
    }
}

void TabBar::mouseDown (const juce::MouseEvent& e)
{
    if (const int i = tabAt (e.x); i >= 0 && onChange) onChange (i);
}

void TabBar::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (const int i = tabAt (e.x); i >= 0 && onDoubleClick) onDoubleClick (i);
}

void TabBar::mouseMove (const juce::MouseEvent& e)
{
    if (const int i = tabAt (e.x); std::exchange (hovered, i) != i) repaint();
}

Hint TabBar::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int i = tabAt (p.x);
    if (i < 0) return { "Editors", {} };
    const auto& t = tabs[(std::size_t) i];
    return { t.label, { { "Click", "Show" }, { "Double click", "Maximise" }, { t.shortcut, "Shortcut" } } };
}
}
