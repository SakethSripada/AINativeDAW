#include "TrackList.h"
#include "ui/arrangement/LaneEditor.h"
#include "ui/support/PointerMenu.h"
#include "ui/support/TrackMenu.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

/** The headers of automation lanes, and of the master while its automation is shown. */
namespace daw::ui
{
juce::Rectangle<int> TrackList::areaOf (const ArrangementLayout::Lane& lane) const
{
    return { 0, lane.y - state.top(), getWidth(), ArrangementState::laneHeight };
}

void TrackList::paintLane (juce::Graphics& g, const ArrangementLayout::Lane& lane)
{
    auto area = areaOf (lane);
    const auto* t = workspace.scene.track (lane.channel);
    const auto tint = t != nullptr ? t->color : color::on;
    const bool isHovered = hoveredLane == lane.key;

    const int depth = t != nullptr ? t->depth : 0;

    g.setColour (color::recess);
    g.fillRect (area);
    drawGroove (g, area, 14);
    area.removeFromBottom (1);
    paintMark (g, area, depth, tint);

    area.removeFromLeft (28 + juce::jmin (depth, 4) * 10);
    const auto menu = area.removeFromRight (24);
    if (isHovered)
    {
        g.setColour (color::text2);
        drawIcon (g, Icon::ellipsis, menu.toFloat(), 14.0f);
    }

    area = area.withSizeKeepingCentre (area.getWidth(), 30);
    g.setColour (color::text);
    auto name = area.removeFromTop (15);
    const auto text = values.nameOf (lane.key);
    drawText (g, text, TextStyle::small, name.withTrimmedRight (16));
    g.setColour (isHovered ? color::text : color::text3);
    drawIcon (g, Icon::chevronDown, name.withLeft (juce::jmin (name.getX() + juce::roundToInt (textWidth (text, TextStyle::small)) + 4, name.getRight() - 14)).withWidth (12).toFloat(), 10.0f);

    g.setColour (color::text2);
    drawText (g, textNow (lane.key), TextStyle::small, area);
}

/** From the curve, because the engine only follows it while it plays. */
juce::String TrackList::textNow (const AutomationKey& key) const
{
    const auto* value = values.find (key);
    const auto* curve = workspace.scene.curve (key);
    if (value == nullptr) return {};
    return value->textFor (curve != nullptr ? levelAt (curve->points, workspace.transport.position()) : value->level());
}

void TrackList::paintMaster (juce::Graphics& g, const ArrangementLayout::Row& row)
{
    const juce::Rectangle<int> area (0, row.y - state.top(), getWidth(), row.height - 1);
    const bool isCurrent = workspace.selection.hasTrack (masterChannel);
    if (isCurrent) paintPlate (g, area);
    g.setColour (color::on);
    g.fillRect (area.withWidth (18));
    g.setColour (color::text);
    drawText (g, "Master", TextStyle::strong, area.withTrimmedLeft (28));
    drawGroove (g, area.withBottom (area.getBottom() + 1), 14);
}

void TrackList::setHoveredLane (const ArrangementLayout::Lane* lane)
{
    const auto key = lane != nullptr ? lane->key : AutomationKey {};
    if (key == hoveredLane) return;
    hoveredLane = key;
    for (auto& l : layout.lanes()) repaint (areaOf (l));
}

/** What else to draw: in place of a value that has no curve yet, or in a lane of its own. */
void TrackList::showLaneValues (const ArrangementLayout::Lane& lane)
{
    automationMenu (workspace, lane.channel, [this, shown = lane.key, channel = lane.channel] (const AutomationKey& key)
    {
        auto& lanes = state.openLanes[channel];
        if (workspace.scene.curve (shown) == nullptr && std::find (lanes.begin(), lanes.end(), key) == lanes.end()) std::replace (lanes.begin(), lanes.end(), shown, key);
        if (workspace.onShowAutomation) workspace.onShowAutomation (key);
    }).showMenuAsync (menuAtPointer().withMinimumWidth (180).withStandardItemHeight (24));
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
    menu.showMenuAsync (menuAtPointer().withMinimumWidth (200).withStandardItemHeight (24));
}
}
