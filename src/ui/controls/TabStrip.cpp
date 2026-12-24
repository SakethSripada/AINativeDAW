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

void TabStrip::setTabs (std::vector<Tab> t, Form f)
{
    const auto isSame = [] (const Tab& a, const Tab& b) { return a.icon == b.icon && a.label == b.label && a.shortcut == b.shortcut; };
    if (f == form && std::equal (t.begin(), t.end(), tabs.begin(), tabs.end(), isSame)) return;
    if (f != form || t.size() != tabs.size()) pressed.reset();
    form = f;
    tabs = std::move (t);
    places.assign (tabs.size(), {});
    selected = juce::jmin (selected, (int) tabs.size() - 1);
    hovered = -1;
    resized();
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
    if (form == Form::foldedColumn)
    {
        for (int i = 0; i < (int) tabs.size(); ++i) places[(std::size_t) i] = { 0, i * size::header, getWidth(), size::header };
        more.setVisible (false);
        return repaint();
    }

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

int TabStrip::tabAt (juce::Point<int> p) const
{
    for (int i = 0; i < (int) places.size(); ++i) if (places[(std::size_t) i].contains (p)) return i;
    return -1;
}

int TabStrip::endOfTabs() const
{
    int end = 0;
    for (auto& p : places) end = juce::jmax (end, p.getRight());
    return end;
}

juce::Rectangle<int> TabStrip::freeArea() const
{
    if (form == Form::foldedColumn) return {};
    return getLocalBounds().withLeft (more.isVisible() ? more.getRight() : endOfTabs());
}

int TabStrip::insertionAt (int x) const
{
    int i = 0;
    while (i < (int) places.size() && (isInMenu (i) || x >= places[(std::size_t) i].getCentreX())) ++i;
    return i;
}

void TabStrip::setInsertion (int i)         { if (std::exchange (insertion, i) != i) repaint(); }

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

        if (form == Form::foldedColumn)
        {
            g.setColour (i == hovered ? color::text : color::text2);
            drawIcon (g, t.icon, cell.toFloat(), (float) iconSize);
            continue;
        }

        const bool isSelected = i == selected && form == Form::row;
        if (isSelected)
        {
            fillRounded (g, cell.toFloat(), color::raised, size::radiusSheet, topCorners);
            if (hasFocus) drawPill (g, juce::Rectangle<int> (cell.getX() + padding, cell.getBottom() - 5, iconSize, 2).toFloat(), color::on);
        }

        cell.reduce (padding, 0);
        g.setColour (isSelected || i == hovered ? color::text : color::text2);
        drawIcon (g, t.icon, cell.removeFromLeft (iconSize).toFloat(), (float) iconSize);
        cell.removeFromLeft (between);
        const auto style = isSelected ? TextStyle::strong : TextStyle::body;
        drawText (g, t.label, style, cell);
        if (! showsShortcuts) continue;
        cell.removeFromLeft (juce::roundToInt (textWidth (t.label, style)) + between);
        g.setColour (color::text3);
        drawText (g, t.shortcut, TextStyle::small, cell);
    }

    if (insertion < 0) return;
    const int x = insertion < (int) places.size() && ! isInMenu (insertion) ? places[(std::size_t) insertion].getX() : endOfTabs();
    drawPill (g, juce::Rectangle<int> (juce::jmax (0, x - 1), 4, 3, getHeight() - 8).toFloat(), color::select);
}

void TabStrip::mouseDown (const juce::MouseEvent& e)
{
    pressed = tabAt (e.getPosition());
    isDragging = false;
    if (e.mods.isPopupMenu()) { if (onMenu) onMenu (*pressed); }
    else if (form == Form::row && *pressed >= 0 && onChange) onChange (*pressed);
}

void TabStrip::mouseDrag (const juce::MouseEvent& e)
{
    if (! onDrag || e.mods.isPopupMenu() || (! isDragging && (! pressed || e.getDistanceFromDragStart() < startOfDrag))) return;
    isDragging = true;
    onDrag (pressed.value_or (-1), e);
}

void TabStrip::mouseUp (const juce::MouseEvent& e)
{
    if (std::exchange (isDragging, false)) return onDrop();
    if (form != Form::row && ! e.mods.isPopupMenu() && onChange && pressed) onChange (*pressed >= 0 ? *pressed : selected);
}

void TabStrip::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (form == Form::row && onDoubleClick) onDoubleClick (tabAt (e.getPosition()));
}

void TabStrip::mouseMove (const juce::MouseEvent& e)
{
    if (const int i = tabAt (e.getPosition()); std::exchange (hovered, i) != i) repaint();
}

Hint TabStrip::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int i = tabAt (p);
    std::vector<Hint::Action> actions;
    if (i >= 0) actions.push_back ({ "Click", "Show" });
    if (onDrag) actions.push_back ({ "Drag", i >= 0 ? "Move" : "Move all" });
    if (form == Form::row && onDoubleClick) actions.push_back ({ "Double click", "Maximize" });
    if (onMenu) actions.push_back ({ "Right click", "Menu" });
    if (i >= 0 && tabs[(std::size_t) i].shortcut.isNotEmpty()) actions.push_back ({ tabs[(std::size_t) i].shortcut, "Shortcut" });
    return { i >= 0 ? tabs[(std::size_t) i].label : getTitle(), std::move (actions) };
}
}
