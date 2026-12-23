#include "TrackList.h"
#include "ui/arrangement/LaneEditor.h"
#include "ui/support/TrackMenu.h"
#include "ui/theme/Text.h"

/** The headers of automation lanes, and of the master while its automation is shown. */
namespace daw::ui
{
juce::Rectangle<int> TrackList::areaOf (const ArrangementLayout::Lane& lane) const
{
    return { 0, lane.y - state.scrollY, getWidth(), ArrangementState::laneHeight };
}

void TrackList::paintLane (juce::Graphics& g, const ArrangementLayout::Lane& lane)
{
    auto area = areaOf (lane);
    const auto* t = workspace.scene.track (lane.channel);
    const auto tint = t != nullptr ? t->colour : colour::on;
    const bool isHovered = hoveredLane == lane.key;

    g.setColour (colour::recess);
    g.fillRect (area);
    g.setColour (colour::ground);
    g.fillRect (area.removeFromBottom (1));
    g.setColour (tint);
    g.fillRect (area.removeFromLeft (5));

    area.removeFromLeft (28 + (t != nullptr ? juce::jmin (t->depth, 4) * 10 : 0));
    const auto menu = area.removeFromRight (24);
    if (isHovered)
    {
        g.setColour (colour::text2);
        drawIcon (g, Icon::ellipsis, menu.toFloat(), 14.0f);
    }

    area = area.withSizeKeepingCentre (area.getWidth(), 30);
    g.setColour (colour::text);
    drawText (g, values.nameOf (lane.key), TextStyle::small, area.removeFromTop (15));

    if (const auto* value = values.find (lane.key))
    {
        g.setColour (colour::text2);
        drawText (g, value->textFor (value->level()), TextStyle::small, area);
    }
}

void TrackList::paintMaster (juce::Graphics& g, const ArrangementLayout::Row& row)
{
    const juce::Rectangle<int> area (0, row.y - state.scrollY, getWidth(), row.height - 1);
    const bool isCurrent = workspace.selection.hasTrack (masterChannel);
    g.setColour (isCurrent ? colour::row : colour::panel);
    g.fillRect (area);
    g.setColour (colour::on);
    g.fillRect (area.withWidth (5));
    g.setColour (colour::text);
    drawText (g, "Master", isCurrent ? TextStyle::strong : TextStyle::body, area.withTrimmedLeft (33));
    g.setColour (colour::ground);
    g.fillRect (0, area.getBottom(), getWidth(), 1);
}

void TrackList::setHoveredLane (const ArrangementLayout::Lane* lane)
{
    const auto key = lane != nullptr ? lane->key : AutomationKey {};
    if (key == hoveredLane) return;
    hoveredLane = key;
    for (auto& l : layout.lanes()) repaint (areaOf (l));
}

void TrackList::showLaneMenu (const ArrangementLayout::Lane& lane)
{
    const auto key = lane.key;
    const int channel = lane.channel;
    const bool hasPoints = workspace.scene.curve (key) != nullptr;
    juce::PopupMenu menu;
    menu.addSubMenu ("Automate", automationMenu (workspace, channel));
    menu.addSeparator();
    if (hasPoints)
        menu.addItem ("Clear automation", [this, key, channel]
        {
            // The lane stays, to draw something else in it.
            state.keepLane (channel, key);
            setCurve (workspace, key, {});
        });
    else
        menu.addItem ("Close lane", [this, key, channel]
        {
            std::erase (state.openLanes[channel], key);
            if (state.openLanes[channel].empty() && ! workspace.scene.isAutomated (channel)) state.openLanes.erase (channel);
            if (onLayoutChanged) onLayoutChanged();
        });
    menu.addItem ("Hide automation of this track", [this, channel] { if (onToggleAutomation) onToggleAutomation (channel); });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (200).withStandardItemHeight (24));
}
}
