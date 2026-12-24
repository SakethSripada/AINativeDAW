#pragma once

#include "ui/arrangement/ArrangementLayout.h"
#include "ui/support/Motion.h"
#include <functional>
#include <map>
#include <vector>

namespace daw::ui
{
/** Where clips are drawn on their way from one place to another, and those that come and go. The
    layout has every clip where it belongs already; this only knows the ones that aren't there yet.

    Times are kept in ticks and heights in the content, so the view may scroll and zoom meanwhile. */
class ClipMotion
{
public:
    using Block = ArrangementLayout::Block;
    using Row = ArrangementLayout::Row;

    /** One clip as it is drawn now. */
    struct Moving
    {
        Block block;                        // where it is going, or where it was if it is leaving
        motion::Glide start, end, top, bottom;
        motion::Glide origin;               // of its content, which stays where it is while an edge moves
        motion::Glide presence { 1.0 };
        bool isLeaving = false;

        /** Its area, at whole pixels, `top` pixels down the content. */
        juce::Rectangle<int> area (const TimeAxis&, int viewTop) const;
        /** The clip to draw there, and by how many ticks its content is off. */
        std::pair<Block, double> shown() const;
    };

    /** What a change did to one clip on one row: it was there, it is there now, or both. */
    struct Change { const Block* before = nullptr; const Row* rowBefore = nullptr; const Block* now = nullptr; const Row* rowNow = nullptr; };

    /** The same clip on its own row, or as part of a group on another one. */
    struct Key
    {
        int clip = 0, channel = 0;
        Block::Type type = Block::Type::whole;
        static Key of (const Block& b)              { return { b.clip, b.channel, b.type }; }
        auto operator<=> (const Key&) const = default;
    };

    /** Lets the clips go on to where they are now. What was cut or put together stays still, because
        nothing of it is elsewhere. Pairs of the same clip have to be one change. Those that stop on their
        way are handed over as they were last drawn, because that has to be painted over. */
    void begin (const std::vector<Change>&, double seconds, const std::function<void (const Moving&)>& onStopped);

    /** Tells about every area that has to be painted again, before and after the step. */
    template <class Mark>
    void step (double seconds, const TimeAxis& axis, int viewTop, Mark&& mark)
    {
        for (auto place = moving.begin(); place != moving.end();)
        {
            auto& m = place->second;
            const auto before = m.area (axis, viewTop);
            const bool isMoving = advance (m, seconds, axis);
            mark (before);
            if (const auto now = m.area (axis, viewTop); now != before) mark (now);
            place = isMoving ? std::next (place) : moving.erase (place);
        }
    }

    bool isEmpty() const                            { return moving.empty(); }
    void clear()                                    { moving.clear(); }

    /** Null for a clip that is where it belongs. */
    const Moving* find (const Block& b) const       { const auto found = moving.find (Key::of (b)); return found != moving.end() ? &found->second : nullptr; }
    const std::map<Key, Moving>& all() const        { return moving; }

private:
    /** Nobody can follow more than this at once, so they are just there. */
    static constexpr std::size_t most = 120;

    std::map<Key, Moving> moving;

    static bool advance (Moving&, double seconds, const TimeAxis&);
};
}
