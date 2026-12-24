#include "ToolRow.h"
#include <algorithm>

namespace daw::ui
{
namespace
{
constexpr int moreWidth = 24;

int labelWidth (const juce::String& label)      { return label.isEmpty() ? 0 : juce::roundToInt (std::ceil (textWidth (label, TextStyle::body))) + size::relatedGap; }
}

ToolRow::ToolRow()
{
    setInterceptsMouseClicks (false, true);
    addChildComponent (more);
    more.setMenu ([this] { return menu(); });
}

void ToolRow::add (juce::Component& component, ToolItem& tool, Place place)
{
    addAndMakeVisible (component);
    items.push_back ({ &component, &tool, std::move (place) });
}

bool ToolRow::isInMenu (const juce::Component& c) const
{
    return std::ranges::any_of (items, [&] (auto& i) { return i.component == &c && i.isInMenu; });
}

int ToolRow::widthOf (const Item& i)    { return labelWidth (i.place.label) + (i.place.width > 0 ? i.place.width : i.tool->idealWidth()); }

int ToolRow::widthOfAll() const
{
    int width = 0;
    bool isAnyInMenu = false;

    for (const auto side : { Side::left, Side::right })
    {
        const Item* before = nullptr;
        for (auto& i : items)
        {
            isAnyInMenu = isAnyInMenu || i.isInMenu;
            if (i.place.side != side || i.isInMenu) continue;
            if (before != nullptr) width += before->place.group == i.place.group ? size::gap : size::groupGap;
            width += i.width;
            before = &i;
        }

        if (side == Side::left && before != nullptr) width += size::groupGap;
    }

    return width + (isAnyInMenu ? moreWidth + size::gap : 0);
}

void ToolRow::refit()
{
    if (std::ranges::any_of (items, [] (auto& i) { return i.width != widthOf (i); })) resized();
}

void ToolRow::resized()
{
    for (auto& i : items) { i.isInMenu = false; i.width = widthOf (i); }

    while (widthOfAll() > getWidth())
    {
        Item* least = nullptr;
        for (auto& i : items) if (! i.isInMenu && (least == nullptr || i.place.importance <= least->place.importance)) least = &i;
        if (least == nullptr) break;
        least->isInMenu = true;
    }

    auto area = getLocalBounds().withSizeKeepingCentre (getWidth(), juce::jmin (getHeight(), size::controlHeight));
    more.setVisible (std::ranges::any_of (items, &Item::isInMenu));
    if (more.isVisible())
    {
        more.setBounds (area.removeFromRight (moreWidth));
        area.removeFromRight (size::gap);
    }

    for (const auto side : { Side::left, Side::right })
    {
        const Item* before = nullptr;
        for (auto& i : items)
        {
            if (i.place.side != side) continue;
            i.component->setVisible (! i.isInMenu);
            if (i.isInMenu) continue;

            const int gap = before == nullptr ? 0 : before->place.group == i.place.group ? size::gap : size::groupGap;
            if (side == Side::left) area.removeFromLeft (gap); else area.removeFromRight (gap);
            auto place = side == Side::left ? area.removeFromLeft (i.width) : area.removeFromRight (i.width);
            i.labelArea = place.removeFromLeft (labelWidth (i.place.label));
            i.component->setBounds (place);
            before = &i;
        }
    }

    middle = area.reduced (size::groupGap, 0);

    // Views refit after every edit, and the tools paint themselves.
    std::vector<Label> now;
    for (auto& i : items) if (i.place.label.isNotEmpty()) now.push_back ({ i.labelArea, i.component->isVisible(), i.component->isEnabled() });
    if (std::exchange (labels, now) != now) repaint();
}

void ToolRow::paint (juce::Graphics& g)
{
    for (auto& i : items)
    {
        if (i.place.label.isEmpty() || ! i.component->isVisible()) continue;
        g.setColour (i.component->isEnabled() ? color::text2 : color::textOff);
        drawText (g, i.place.label, TextStyle::body, i.labelArea);
    }
}

juce::PopupMenu ToolRow::menu()
{
    juce::PopupMenu result;
    int group = 0;
    for (auto& i : items)
    {
        if (! i.isInMenu) continue;
        if (result.getNumItems() > 0 && i.place.group != group) result.addSeparator();
        group = i.place.group;
        i.tool->addTo (result);
    }
    return result;
}
}
