#pragma once

#include "ui/shell/layout/Solver.h"
#include <functional>

namespace daw::ui::layout
{
struct DropTarget
{
    Place place;
    juce::Rectangle<int> preview;       // exactly where the view will be
    std::string words;                  // "Right of Song"
};

/** What moving a view, or its whole group, to a place would come to. Nothing if that would change nothing or leave no room. */
std::optional<DropTarget> targetFor (const Layout&, View moved, bool wholeGroup, juce::Rectangle<int> area, const Place&);

/** What letting go of a view, or of its whole group, does at a position. Where it would change
    nothing, or no room is left, there is no target. The function gives the place among the tabs of
    the group with that view in front, for a distance from the group's left. */
std::optional<DropTarget> dropTargetAt (const Layout&, View dragged, bool wholeGroup, juce::Rectangle<int> area,
                                        juce::Point<int> position, const std::function<int (View, int)>& tabIndexAt);
}
