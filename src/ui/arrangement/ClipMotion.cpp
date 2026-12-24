#include "ClipMotion.h"
#include <algorithm>
#include <set>

namespace daw::ui
{
namespace
{
using Block = ArrangementLayout::Block;

bool covers (const Block& outer, const Block& inner)        { return outer.start <= inner.start && inner.end <= outer.end; }
bool overlap (const Block& a, const Block& b)               { return a.start < b.end && b.start < a.end; }

/** Whether a new clip is a part that was cut off another one, or one that is gone went back into it. */
bool isPart (const ClipMotion::Change& part, const ClipMotion::Change& whole)
{
    if (whole.before == nullptr || whole.now == nullptr) return false;
    const auto& [with, without] = part.before == nullptr ? std::pair (whole.before, whole.now) : std::pair (whole.now, whole.before);
    const auto& alone = part.before == nullptr ? *part.now : *part.before;
    const auto* row = part.before == nullptr ? part.rowNow : part.rowBefore;
    return row->track == whole.rowNow->track && covers (*with, alone) && ! overlap (*without, alone);
}
}

juce::Rectangle<int> ClipMotion::Moving::area (const TimeAxis& axis, int viewTop) const
{
    const auto pixelAt = [&] (double ticks) { return (int) std::floor ((ticks - axis.origin) / axis.ticksPerPixel + 0.500001); };
    const int left = pixelAt (start.value()) + 1, y = juce::roundToInt (top.value());
    return juce::Rectangle<int>::leftTopRightBottom (left, y, juce::jmax (left + 1, pixelAt (end.value())), juce::jmax (y + 1, juce::roundToInt (bottom.value()))).translated (0, -viewTop);
}

std::pair<Block, double> ClipMotion::Moving::shown() const
{
    auto b = block;
    const double off = origin.value() - origin.target();
    b.start = std::llround (start.value() - off);
    b.end = std::max (b.start + 1, (Ticks) std::llround (end.value() - off));
    if (! b.isAudio) b.offset += b.start - block.start;
    return { b, off };
}

void ClipMotion::begin (const std::vector<Change>& changes, double seconds, const std::function<void (const Moving&)>& onStopped)
{
    if (changes.size() > most)
    {
        for (auto& [key, m] : moving) onStopped (m);
        return clear();
    }

    std::set<Key> still;

    for (auto& part : changes)
        if (part.before == nullptr || part.now == nullptr)
            for (auto& whole : changes)
                if (isPart (part, whole))
                {
                    still.insert (Key::of (part.now != nullptr ? *part.now : *part.before));
                    still.insert (Key::of (*whole.now));
                }

    for (auto& c : changes)
    {
        const auto key = Key::of (c.now != nullptr ? *c.now : *c.before);

        if (still.count (key) > 0)
        {
            if (const auto known = moving.find (key); known != moving.end())
            {
                onStopped (known->second);
                moving.erase (known);
            }
            continue;
        }

        const auto [entry, isNew] = moving.try_emplace (key);
        auto& m = entry->second;

        if (isNew)
        {
            const auto& from = c.before != nullptr ? *c.before : *c.now;
            const auto [top, bottom] = ArrangementLayout::heightsOf (c.before != nullptr ? *c.rowBefore : *c.rowNow, from);
            m.start.jump ((double) from.start);
            m.end.jump ((double) from.end);
            m.origin.jump ((double) from.start);
            m.top.jump (top);
            m.bottom.jump (bottom);
            m.presence.jump (c.before != nullptr ? 1.0 : 0.0);
            m.block = from;
        }

        m.isLeaving = c.now == nullptr;
        m.presence.fadeTo (m.isLeaving ? 0.0 : 1.0, m.isLeaving ? motion::time::vanish : motion::time::appear);
        if (m.isLeaving) continue;

        // Its content goes along when the whole clip moves, and stays when only an edge does.
        const auto& now = *c.now;
        if (now.end - now.start == m.block.end - m.block.start) m.origin.to (m.origin.target() + (double) (now.start - m.block.start), seconds);
        const auto [top, bottom] = ArrangementLayout::heightsOf (*c.rowNow, now);
        m.start.to ((double) now.start, seconds);
        m.end.to ((double) now.end, seconds);
        m.top.to (top, seconds);
        m.bottom.to (bottom, seconds);
        m.block = now;
    }
}

bool ClipMotion::advance (Moving& m, double seconds, const TimeAxis& axis)
{
    const double close = axis.ticksPerPixel * 0.25;
    bool isMoving = m.presence.step (seconds, 0.02);
    for (auto* time : { &m.start, &m.end, &m.origin }) isMoving = time->step (seconds, close) || isMoving;
    for (auto* height : { &m.top, &m.bottom })         isMoving = height->step (seconds, 0.25) || isMoving;
    return isMoving;
}
}
