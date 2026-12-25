#include "ArrangementLayout.h"
#include "model/Clips.h"
#include "ui/arrangement/TrackList.h"
#include "ui/support/Selection.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
void ArrangementLayout::addRow (const Scene& scene, const ArrangementState& state, int channel, int height, bool isGroup)
{
    Row row { channel, rowList.empty() ? 0 : rowList.back().end(), height, isGroup };

    if (const auto open = state.openLanes.find (channel); open != state.openLanes.end())
    {
        const auto add = [&] (const AutomationKey& key)
        {
            laneList.push_back ({ channel, row.end(), key });
            row.lanesHeight += ArrangementState::laneHeight;
        };

        const auto& asked = open->second;
        for (auto& key : asked) add (key);
        for (auto& item : scene.automationList()) if (item.channel == channel && std::find (asked.begin(), asked.end(), item.key) == asked.end()) add (item.key);
    }

    rowPlaces[channel] = rowList.size();
    rowList.push_back (row);
}

void ArrangementLayout::update (const Scene& scene, const ArrangementState& state)
{
    const auto shown = rowList, before = settled;
    rowList.clear();
    rowPlaces.clear();
    laneList.clear();

    fold (scene, state);

    // One row like any other is enough for a group whose own clips show all that it plays, or that has none.
    std::set<int> hidesClips;
    if (! foldedInto.empty())
        for (auto& c : scene.clipList()) if (const auto group = foldedInto.find (c.owner); group != foldedInto.end()) hidesClips.insert (group->second);

    for (auto& t : scene.trackList())
    {
        if (foldedInto.count (t.number) > 0) continue;
        const auto own = state.heights.find (t.number);
        const bool isTall = isFolded (t.number) ? hidesClips.contains (t.number) : t.isGroup && playing.contains (t.number);
        const int height = own != state.heights.end() ? own->second : isTall ? ArrangementState::groupHeight : ArrangementState::trackHeight;
        addRow (scene, state, t.number, height, t.isGroup);
    }

    if (state.openLanes.count (masterChannel) > 0) addRow (scene, state, masterChannel, ArrangementState::masterHeight, false);
    settled = rowList;

    // A height that is dragged follows the hand. Anything else that changes the rows moves them.
    const auto isSame = [] (const Row& a, const Row& b) { return a.track == b.track && a.lanesHeight == b.lanesHeight; };
    const bool areOthers = ! std::equal (before.begin(), before.end(), settled.begin(), settled.end(), isSame);

    for (auto& old : shown)
        if (const auto now = rowPlaces.find (old.track); now != rowPlaces.end() && (areOthers || glides.count (old.track) > 0))
            glides.try_emplace (old.track, (double) old.y).first->second.to (settled[now->second].y, motion::time::panel);

    std::erase_if (glides, [&] (auto& g) { return ! g.second.isMoving() || rowPlaces.count (g.first) == 0; });
    std::erase_if (lifted, [&] (int track) { return rowPlaces.count (track) == 0; });
    place();

    blockLists.resize (rowList.size());
    for (auto& list : blockLists) list.clear();

    for (auto& c : scene.clipList())
    {
        const auto* pattern = scene.pattern (c.pattern);
        if (pattern == nullptr && ! c.audio) continue;
        Block whole { Block::Type::whole, c.number, c.pattern, 0, c.start, c.end(), c.offset, c.mute, 0.0f, 1.0f, c.owner };
        whole.take = c.take;
        whole.isLinked = pattern != nullptr && pattern->uses > 1;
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
            summary.channel = c.owner;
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

    for (auto& list : blockLists)
    {
        std::vector<Block*> large;
        for (auto& b : list) if (b.type != Block::Type::summary) large.push_back (&b);
        layer (large);
    }

    placeSummaries();
}

/** Which groups hide their tracks, and in which row each hidden track is. */
void ArrangementLayout::fold (const Scene& scene, const ArrangementState& state)
{
    foldedGroups.clear();
    foldedInto.clear();
    playing.clear();

    if (std::none_of (scene.trackList().begin(), scene.trackList().end(), [] (auto& t) { return t.isGroup; })) return;

    for (auto& c : scene.clipList()) playing.insert (c.owner);

    const auto isDrum = [&] (const TrackItem& t)
    {
        const auto& devices = scene.devicesOn (t.number);
        return std::any_of (devices.begin(), devices.end(), [] (auto& d) { return d.type == "drum"; }) || isDrums (t);
    };

    std::map<int, bool> isBeat;         // by group: only drums in it, and none with clips of its own
    for (auto t = scene.trackList().rbegin(); t != scene.trackList().rend(); ++t)
    {
        const auto known = isBeat.find (t->number);
        const bool fits = t->isGroup ? known != isBeat.end() && known->second : isDrum (*t);
        if (t->parent != 0) { auto& outer = isBeat.try_emplace (t->parent, true).first->second; outer = outer && fits && playing.count (t->number) == 0; }
    }

    for (auto& t : scene.trackList())
    {
        if (const auto outer = foldedInto.find (t.parent); outer != foldedInto.end()) foldedInto[t.number] = outer->second;
        else if (isFolded (t.parent))                                                foldedInto[t.number] = t.parent;

        if (! t.isGroup) continue;
        const auto chosen = state.folded.find (t.number);
        if (chosen != state.folded.end() ? chosen->second : isBeat[t.number] && playing.count (t.number) > 0) foldedGroups.insert (t.number);
    }
}

/** The clips of hidden tracks lie in a strip, a line for each track, or for several where clips overlap. It
    is at the bottom of the row if the group has clips itself. */
void ArrangementLayout::placeSummaries()
{
    for (std::size_t i = 0; i < blockLists.size(); ++i)
    {
        std::map<int, std::vector<Block*>> byTrack;
        for (auto& b : blockLists[i]) if (b.type == Block::Type::summary) byTrack[b.channel].push_back (&b);
        if (byTrack.empty()) continue;

        int lines = 0;
        for (auto& [track, blocks] : byTrack)
        {
            const int used = layer (blocks);
            for (auto* b : blocks) b->slot += (float) lines;
            lines += used;
        }
        for (auto& [track, blocks] : byTrack) for (auto* b : blocks) b->slots = (float) lines;

        const bool hasOwn = std::any_of (blockLists[i].begin(), blockLists[i].end(), [] (auto& b) { return b.type != Block::Type::summary; });
        for (auto* rows : { &rowList, &settled }) (*rows)[i].strip = hasOwn ? juce::jlimit (6, 24, (*rows)[i].height / 3) : (*rows)[i].height - 5;
    }
}

/** Puts the rows, and the lanes below them, where they are shown. */
void ArrangementLayout::place()
{
    int top = liftedTop;

    for (std::size_t i = 0; i < rowList.size(); ++i)
    {
        auto& row = rowList[i];
        const auto glide = glides.find (row.track);
        row.y = glide != glides.end() ? juce::roundToInt (glide->second.value()) : settled[i].y;
        if (isLifted (row.track)) { row.y = top; top = row.end(); }
    }

    std::map<int, int> below;           // the lanes of each row, from its end down
    for (auto& lane : laneList)
    {
        const auto& row = rowList[rowPlaces[lane.channel]];
        lane.y = row.bottom() + below[lane.channel]++ * ArrangementState::laneHeight;
    }
}

bool ArrangementLayout::step (double seconds)
{
    if (glides.empty()) return false;
    for (auto& [track, glide] : glides) glide.step (seconds, 0.4);
    std::erase_if (glides, [] (auto& g) { return ! g.second.isMoving(); });
    place();
    return true;
}

void ArrangementLayout::lift (std::vector<int> tracks, int top)
{
    if (tracks.empty())
        for (int track : lifted)
            if (const auto* row = rowOf (track))
            {
                motion::Glide glide ((double) row->y);
                glide.to (settled[indexOf (*row)].y, motion::time::panel);
                if (glide.isMoving()) glides[track] = glide;
            }

    lifted = std::move (tracks);
    liftedTop = top;
    place();
}

/** Whether their fades cover just what they have in common, up to what rounding between seconds and beats does. */
bool ArrangementLayout::areCrossfaded (const Block& block, const Block& next)
{
    const auto overlap = block.end - next.start;
    if (! block.isAudio || ! next.isAudio || block.mute || next.mute || block.start >= next.start || block.end >= next.end || overlap < clips::touching) return false;
    const auto covers = [&] (Ticks fade) { return std::abs (fade - overlap) <= std::max (clips::touching, overlap / 50); };
    return covers (block.fadeOut) && covers (next.fadeIn);
}

const ArrangementLayout::Block* ArrangementLayout::fadedInto (const std::vector<Block>& list, const Block& block)
{
    if (block.fadesFrom == 0) return nullptr;
    const auto found = std::find_if (list.begin(), list.end(), [&] (auto& b) { return b.clip == block.fadesFrom && b.type == block.type; });
    return found != list.end() ? &*found : nullptr;
}

/** Clips that overlap share the height of their row, so that everything that plays can be seen. Only audio that is
    crossfaded lies in one line. Returns the most that lie over each other. */
int ArrangementLayout::layer (std::vector<Block*>& blocks)
{
    std::vector<const Block*> ends;     // of each layer
    std::vector<Block*> together;       // that overlap, directly or through others
    Ticks lastEnd = 0;
    int most = 1;

    const auto share = [&]
    {
        for (auto* b : together) b->slots = (float) ends.size();
        most = std::max (most, (int) ends.size());
        together.clear();
        ends.clear();
    };

    for (auto* b : blocks)
    {
        if (b->start > lastEnd - clips::touching) share();
        auto free = std::find_if (ends.begin(), ends.end(), [&] (auto* last) { return areCrossfaded (*last, *b); });
        b->fadesFrom = free != ends.end() ? (*free)->clip : 0;
        if (free == ends.end()) free = std::find_if (ends.begin(), ends.end(), [&] (auto* last) { return b->start > last->end - clips::touching; });
        if (free == ends.end()) free = ends.insert (free, nullptr);
        *free = b;
        b->slot = (float) (free - ends.begin());
        lastEnd = std::max (lastEnd, b->end);
        together.push_back (b);
    }

    share();
    return most;
}

std::pair<int, int> ArrangementLayout::heightsOf (const Row& row, const Block& block)
{
    const bool isSmall = block.type == Block::Type::summary;
    const int end = row.bottom() - 3, top = isSmall ? end - row.strip : row.y + 2;
    const int bottom = isSmall || row.strip == 0 || row.strip >= row.height - 5 ? end : end - row.strip - 1;
    if (block.slots <= 1.0f) return { top, bottom };
    const float step = (float) (bottom - top) / block.slots;
    const int first = juce::roundToInt ((float) top + step * block.slot);
    return { first, first + juce::jmax (1, juce::roundToInt (step) - 1) };
}

const ArrangementLayout::Row* ArrangementLayout::rowOrLanesAt (int y) const
{
    const auto isThere = [y] (const Row& r) { return y >= r.y && y < r.end(); };

    if (isMoving())             // they may lie over each other, the ones that are held on top
    {
        const Row* found = nullptr;
        for (auto& row : rowList) if (isThere (row) && (found == nullptr || isLifted (row.track))) found = &row;
        return found;
    }

    const auto after = std::upper_bound (rowList.begin(), rowList.end(), y, [] (int value, const Row& r) { return value < r.y; });
    return after != rowList.begin() && isThere (*std::prev (after)) ? &*std::prev (after) : nullptr;
}

const ArrangementLayout::Row* ArrangementLayout::rowAt (int y) const
{
    const auto* row = rowOrLanesAt (y);
    return row != nullptr && y < row->bottom() ? row : nullptr;
}

const ArrangementLayout::Lane* ArrangementLayout::laneAt (int y) const
{
    const auto* row = rowOrLanesAt (y);
    if (row == nullptr || y < row->bottom()) return nullptr;
    const auto found = std::find_if (laneList.begin(), laneList.end(), [&] (auto& l) { return l.channel == row->track && y >= l.y && y < l.bottom(); });
    return found != laneList.end() ? &*found : nullptr;
}

const ArrangementLayout::Row* ArrangementLayout::rowOf (int track) const
{
    const auto place = rowPlaces.find (track);
    return place != rowPlaces.end() ? &rowList[place->second] : nullptr;
}

const ArrangementLayout::Row* ArrangementLayout::rowShowing (int track) const
{
    const auto group = foldedInto.find (track);
    return rowOf (group != foldedInto.end() ? group->second : track);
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

ArrangementLayout::Hit ArrangementLayout::hitTest (juce::Point<int> p, const TimeAxis& axis, bool withSummaries) const
{
    const auto* row = rowAt (p.y);
    if (row == nullptr) return {};
    const auto& list = blockLists[indexOf (*row)];

    const auto onTakes = [&] (const Block& b) -> Hit
    {
        const auto control = takeControl (b, axis);
        const int top = b.slots > 1.0f ? heightsOf (*row, b).first : row->y;
        if (! control || p.y < top || p.y - top >= clipBandHeight + 2 || p.x < control->first || p.x >= control->second) return {};
        return { &b, p.x < control->first + takeArrow ? Zone::previousTake : p.x >= control->second - takeArrow ? Zone::nextTake : Zone::takes };
    };

    // Where two are crossfaded each keeps its own edge, also the one that lies below.
    for (auto& next : list)
        if (const auto* b = fadedInto (list, next); b != nullptr && next.type != Block::Type::summary)
        {
            const auto [top, bottom] = heightsOf (*row, *b);
            const double right = axis.toX (b->end), edge = std::min (6.0, axis.pixels (b->end - next.start) / 3.0);
            if (p.x >= right - edge && p.x < right && (b->slots <= 1.0f || (p.y >= top && p.y <= bottom))) return { b, Zone::end };
        }

    // The last one is drawn on top.
    for (auto b = list.rbegin(); b != list.rend(); ++b)
    {
        if (b->type == Block::Type::summary && ! withSummaries) continue;
        const auto takes = onTakes (*b);
        if (takes && isBesideClip (*b, *takeControl (*b, axis), axis)) return takes;
        const double x = p.x, left = axis.toX (b->start), right = axis.toX (b->end);
        if (x < left || x >= right) continue;

        if (b->type == Block::Type::summary) return { &*b, Zone::body };
        const auto [top, bottom] = heightsOf (*row, *b);
        if (b->slots > 1.0f && (p.y < top || p.y > bottom)) continue;
        const int fromTop = b->slots > 1.0f ? p.y - top : p.y - row->y, height = b->slots > 1.0f ? bottom - top : row->height;

        // On a short clip the edges shrink, so that the middle always moves it.
        const double edge = std::min (6.0, (right - left) / 4.0);
        if (x < left + edge)   return { &*b, Zone::start };
        if (x >= right - edge) return { &*b, Zone::end };

        if (takes) return takes;

        if (b->isAudio && height >= 36 && right - left >= 60.0)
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
