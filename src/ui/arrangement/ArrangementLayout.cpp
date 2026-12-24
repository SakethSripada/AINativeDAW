#include "ArrangementLayout.h"
#include "ui/support/Selection.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
void ArrangementLayout::addRow (const Scene& scene, const ArrangementState& state, int channel, int height, bool isGroup)
{
    Row row { channel, totalHeight(), height, isGroup };

    if (const auto open = state.openLanes.find (channel); open != state.openLanes.end())
    {
        const auto add = [&] (const AutomationKey& key)
        {
            laneList.push_back ({ channel, row.end(), key });
            row.lanesHeight += ArrangementState::laneHeight;
        };

        for (auto& item : scene.automationList()) if (item.channel == channel) add (item.key);
        for (auto& key : open->second)            if (scene.curve (key) == nullptr) add (key);
    }

    rowPlaces[channel] = rowList.size();
    rowList.push_back (row);
}

void ArrangementLayout::update (const Scene& scene, const ArrangementState& state)
{
    rowList.clear();
    rowPlaces.clear();
    laneList.clear();

    std::map<int, int> foldedInto;      // a hidden track and the group whose row stands for it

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
        addRow (scene, state, t.number, height, t.isGroup);
    }

    if (state.openLanes.count (masterChannel) > 0) addRow (scene, state, masterChannel, ArrangementState::masterHeight, false);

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
        if (pattern == nullptr && ! c.audio) continue;
        Block whole { Block::Type::whole, c.number, c.pattern, 0, c.start, c.end(), c.offset, c.mute, 0.0f, 1.0f, c.owner };
        whole.take = c.take;
        whole.takesIn = c.takesIn;
        whole.edition = pattern != nullptr ? pattern->edition : c.edition;
        if (c.audio) { whole.isAudio = true; whole.fadeIn = c.audio->fadeIn; whole.fadeOut = c.audio->fadeOut; }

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

        if (pattern == nullptr) continue;

        for (int channel : pattern->channels)
            if (const auto row = rowPlaces.find (channel); channel != c.owner && row != rowPlaces.end())
            {
                auto lane = whole;
                lane.type = Block::Type::lane;
                lane.channel = lane.colorOf = channel;
                blockLists[row->second].push_back (lane);
            }
    }
}

const ArrangementLayout::Row* ArrangementLayout::rowOrLanesAt (int y) const
{
    const auto after = std::upper_bound (rowList.begin(), rowList.end(), y, [] (int value, const Row& r) { return value < r.y; });
    if (after == rowList.begin()) return nullptr;
    const auto& row = *std::prev (after);
    return y < row.end() ? &row : nullptr;
}

const ArrangementLayout::Row* ArrangementLayout::rowAt (int y) const
{
    const auto* row = rowOrLanesAt (y);
    return row != nullptr && y < row->bottom() ? row : nullptr;
}

const ArrangementLayout::Lane* ArrangementLayout::laneAt (int y) const
{
    const auto after = std::upper_bound (laneList.begin(), laneList.end(), y, [] (int value, const Lane& l) { return value < l.y; });
    if (after == laneList.begin()) return nullptr;
    const auto& lane = *std::prev (after);
    return y < lane.bottom() ? &lane : nullptr;
}

const ArrangementLayout::Row* ArrangementLayout::rowOf (int track) const
{
    const auto place = rowPlaces.find (track);
    return place != rowPlaces.end() ? &rowList[place->second] : nullptr;
}

std::pair<double, double> ArrangementLayout::fadeHandles (const Block& b, const TimeAxis& axis)
{
    const double left = axis.toX (b.start), right = axis.toX (b.end), middle = (left + right) / 2.0;
    return { std::min (middle - 8.0, std::max (left + 11.0, axis.toX (b.start + b.fadeIn))),
             std::max (middle + 8.0, std::min (right - 11.0, axis.toX (b.end - b.fadeOut))) };
}

std::optional<std::pair<double, double>> ArrangementLayout::takeControl (const Block& b, const TimeAxis& axis)
{
    constexpr double width = 96.0, name = 40.0, handle = 17.0;      // the handle is that of the fade in the corner
    const double left = axis.toX (b.takesIn.start), right = axis.toX (b.takesIn.end) - (b.isAudio ? handle : 4.0);
    if (b.type != Block::Type::whole || b.take.count < 2 || right - width < left + name) return {};
    return std::pair (right - width, right);
}

bool ArrangementLayout::isBesideClip (const Block& b, const std::pair<double, double>& control, const TimeAxis& axis)
{
    return control.first < axis.toX (b.start) || control.second > axis.toX (b.end);
}

ArrangementLayout::Hit ArrangementLayout::hitTest (juce::Point<int> p, const TimeAxis& axis) const
{
    const auto* row = rowAt (p.y);
    if (row == nullptr) return {};
    const auto& list = blockLists[indexOf (*row)];

    const auto onTakes = [&] (const Block& b) -> Hit
    {
        const auto control = takeControl (b, axis);
        if (! control || p.y - row->y >= clipBandHeight + 2 || p.x < control->first || p.x >= control->second) return {};
        return { &b, p.x < control->first + takeArrow ? Zone::previousTake : p.x >= control->second - takeArrow ? Zone::nextTake : Zone::takes };
    };

    // The last one is drawn on top.
    for (auto b = list.rbegin(); b != list.rend(); ++b)
    {
        if (b->type == Block::Type::summary) continue;
        const auto takes = onTakes (*b);
        if (takes && isBesideClip (*b, *takeControl (*b, axis), axis)) return takes;
        const double x = p.x, left = axis.toX (b->start), right = axis.toX (b->end);
        if (x < left || x >= right) continue;

        // On a short clip the edges shrink, so that the middle always moves it.
        const double edge = std::min (6.0, (right - left) / 4.0);
        if (x < left + edge)   return { &*b, Zone::start };
        if (x >= right - edge) return { &*b, Zone::end };

        if (takes) return takes;

        if (const int fromTop = p.y - row->y; b->isAudio && row->height >= 36 && right - left >= 60.0)
        {
            const auto [fadeIn, fadeOut] = fadeHandles (*b, axis);
            if (fromTop < 11 && std::abs (x - fadeIn) <= 5.0)  return { &*b, Zone::fadeIn };
            if (fromTop < 11 && std::abs (x - fadeOut) <= 5.0) return { &*b, Zone::fadeOut };
            if (fromTop < 5)                                   return { &*b, Zone::gain };
        }

        return { &*b, Zone::body };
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
