#include "ArrangementLayout.h"

namespace daw::ui
{
void ArrangementLayout::update (const Scene& scene, const ArrangementState& state)
{
    rowList.clear();
    rowPlaces.clear();

    std::map<int, int> foldedInto;      // a hidden track and the group whose row stands for it
    int y = 0;

    for (auto& t : scene.trackList())
    {
        if (t.parent != 0)
        {
            const auto outer = foldedInto.find (t.parent);
            if (outer != foldedInto.end())                  { foldedInto[t.number] = outer->second; continue; }
            if (state.folded.count (t.parent) > 0)          { foldedInto[t.number] = t.parent; continue; }
        }

        const auto own = state.heights.find (t.number);
        const int height = own != state.heights.end() ? own->second : t.isGroup ? ArrangementState::groupHeight : ArrangementState::trackHeight;
        rowPlaces[t.number] = rowList.size();
        rowList.push_back ({ t.number, y, height, t.isGroup });
        y += height;
    }

    blockLists.resize (rowList.size());
    for (auto& list : blockLists) list.clear();

    // Hidden tracks share their group's row in the order they have in the list.
    std::map<int, int> hiddenCount;
    std::map<int, int> hiddenPlace;
    for (auto& t : scene.trackList())
        if (const auto group = foldedInto.find (t.number); group != foldedInto.end())
            hiddenPlace[t.number] = hiddenCount[group->second]++;

    for (auto& c : scene.clipList())
    {
        const auto* pattern = scene.pattern (c.pattern);
        if (pattern == nullptr) continue;
        const Block whole { Block::Type::whole, c.number, c.pattern, 0, c.start, c.end(), c.offset, c.mute, 0.0f, 1.0f, c.owner };

        if (const auto row = rowPlaces.find (c.owner); row != rowPlaces.end())
        {
            blockLists[row->second].push_back (whole);
        }
        else if (const auto group = foldedInto.find (c.owner); group != foldedInto.end())
        {
            auto summary = whole;
            summary.type = Block::Type::summary;
            summary.slot = (float) hiddenPlace[c.owner];
            summary.slots = (float) hiddenCount[group->second];
            blockLists[rowPlaces[group->second]].push_back (summary);
        }

        for (int channel : pattern->channels)
            if (const auto row = rowPlaces.find (channel); channel != c.owner && row != rowPlaces.end())
            {
                auto lane = whole;
                lane.type = Block::Type::lane;
                lane.channel = lane.colourOf = channel;
                blockLists[row->second].push_back (lane);
            }
    }
}

const ArrangementLayout::Row* ArrangementLayout::rowAt (int y) const
{
    const auto after = std::upper_bound (rowList.begin(), rowList.end(), y, [] (int value, const Row& r) { return value < r.y; });
    if (after == rowList.begin()) return nullptr;
    const auto& row = *std::prev (after);
    return y < row.bottom() ? &row : nullptr;
}

const ArrangementLayout::Row* ArrangementLayout::rowOf (int track) const
{
    const auto place = rowPlaces.find (track);
    return place != rowPlaces.end() ? &rowList[place->second] : nullptr;
}

ArrangementLayout::Hit ArrangementLayout::hitTest (juce::Point<int> p, const TimeAxis& axis) const
{
    const auto* row = rowAt (p.y);
    if (row == nullptr) return {};
    const auto& list = blockLists[indexOf (*row)];

    // The last one is drawn on top.
    for (auto b = list.rbegin(); b != list.rend(); ++b)
    {
        if (b->type == Block::Type::summary) continue;
        const double x = p.x, left = axis.toX (b->start), right = axis.toX (b->end);
        if (x < left || x >= right) continue;

        // On a short clip the edges shrink, so that the middle always moves it.
        const double edge = std::min (6.0, (right - left) / 4.0);
        return { &*b, x < left + edge ? Zone::start : x >= right - edge ? Zone::end : Zone::body };
    }

    return {};
}

std::vector<int> ArrangementLayout::clipsIn (juce::Rectangle<int> area, const TimeAxis& axis) const
{
    std::vector<int> found;
    const auto start = axis.toTicks (area.getX()), end = axis.toTicks (area.getRight());

    for (auto& row : rowList)
        if (row.y < area.getBottom() && row.bottom() > area.getY())
            for (auto& b : blockLists[indexOf (row)])
                if (b.type != Block::Type::summary && b.start < end && b.end > start)
                    found.push_back (b.clip);

    std::sort (found.begin(), found.end());
    found.erase (std::unique (found.begin(), found.end()), found.end());
    return found;
}
}
