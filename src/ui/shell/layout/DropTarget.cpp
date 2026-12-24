#include "ui/shell/layout/DropTarget.h"
#include <algorithm>

namespace daw::ui::layout
{
namespace
{
constexpr int band = 18, topBand = 6;       // at the window's sides; the tabs at the top stay easy to hit
constexpr float nearSide = 0.3f;            // of a group, where a view goes beside it

/** Whether two trees differ in more than sizes. */
bool hasSameShape (const Node& a, const Node& b)
{
    return a.kind == b.kind && a.views == b.views && a.isFolded == b.isFolded && a.children.size() == b.children.size()
        && std::equal (a.children.begin(), a.children.end(), b.children.begin(), hasSameShape);
}

/** Tries places on copies of the layout, which says both whether one fits and exactly where the view would be. */
struct Attempts
{
    const Layout& layout;
    const View dragged;
    const bool wholeGroup;
    const juce::Rectangle<int> area;
    const Solved solved = solve (layout.main, area, layout.asked);

    std::optional<DropTarget> operator() (Place place, std::string words) const
    {
        const bool isNew = place.kind != Place::Kind::tab;
        if (isNew) place.size = sizeAt (place);

        auto after = layout;
        after.maximized.reset();
        if (! after.move (dragged, place, wholeGroup) || hasSameShape (after.main, layout.main)) return {};
        if (isNew && fits (layout.main, area) && ! fits (after.main, area)) return {};
        ask (after, dragged, area);
        return DropTarget { place, solve (after.main, area, after.asked).groupOf (after.main, dragged)->area, std::move (words) };
    }

    /** Half of what it goes beside at most, so that it never takes over. */
    int sizeAt (const Place& place) const
    {
        const auto room = place.kind == Place::Kind::beside ? solved.groupOf (layout.main, *place.anchor)->area : area;
        const auto least = smallestSize (wholeGroup ? *layout.group (dragged) : Node::of (dragged));
        const auto& info = infoOf (dragged);
        return isRowSide (place.side) ? std::max (least.x, std::min (info.usualWidth, room.getWidth() / 2))
                                      : std::max (least.y, std::min (info.usualHeight, room.getHeight() / 2));
    }
};
}

std::optional<DropTarget> targetFor (const Layout& layout, View moved, bool wholeGroup, juce::Rectangle<int> area, const Place& place)
{
    return Attempts { layout, moved, wholeGroup, area } (place, {});
}

std::optional<DropTarget> dropTargetAt (const Layout& layout, View dragged, bool wholeGroup, juce::Rectangle<int> area,
                                        juce::Point<int> p, const std::function<int (View, int)>& tabIndexAt)
{
    static constexpr const char* edgeWords[] { "Along the left side", "Along the right side", "Along the top", "Along the bottom" };
    static constexpr const char* besideWords[] { "Left of ", "Right of ", "Above ", "Below " };
    const Attempts attempt { layout, dragged, wholeGroup, area };

    if (layout.main.kind != Node::Kind::tabs)
    {
        const int distance[] { p.x - area.getX(), area.getRight() - p.x, p.y - area.getY(), area.getBottom() - p.y };
        for (int i = 0; i < 4; ++i)
            if (distance[i] >= -gutter && distance[i] < ((Side) i == Side::top ? topBand : band))
                if (auto t = attempt ({ Place::Kind::edge, {}, (Side) i }, edgeWords[i])) return t;
    }

    for (auto& g : attempt.solved.groups)
    {
        if (! g.area.contains (p)) continue;
        const auto& node = *layout.group (g.front);
        const auto title = std::string (infoOf (g.front).title);
        const auto asTab = [&] (int index) { return attempt ({ Place::Kind::tab, g.front, Side::right, index }, "Tab with " + title); };

        if (g.isFolded) return asTab (-1);
        const auto body = g.area.withTrimmedTop (node.tabsHeight());
        if (! body.contains (p)) return asTab (tabIndexAt ? tabIndexAt (g.front, p.x - g.area.getX()) : -1);

        const float x = (float) (p.x - body.getX()) / (float) body.getWidth(), y = (float) (p.y - body.getY()) / (float) body.getHeight();
        const float distance[] { x, 1.0f - x, y, 1.0f - y };
        const auto side = (std::size_t) (std::min_element (distance, distance + 4) - distance);
        if (distance[side] < nearSide)
            if (auto t = attempt ({ Place::Kind::beside, g.front, (Side) side }, besideWords[side] + title)) return t;
        return node.contains (dragged) ? std::nullopt : asTab (-1);
    }

    return {};
}
}
