#pragma once

#include "ui/support/Motion.h"
#include "ui/support/NoteEdits.h"
#include <map>
#include <optional>
#include <set>

namespace daw::ui
{
class PitchRows;

/** Notes have no names of their own; in a lane there is one at each place. */
struct NotePlace
{
    Ticks start = 0;
    int pitch = 0;
    auto operator<=> (const NotePlace&) const = default;
};

inline NotePlace placeOf (const Note& n)        { return { n.start, n.pitch }; }

inline std::vector<NotePlace> placesOf (const NoteList& list)
{
    std::vector<NotePlace> places;
    for (auto& n : list) places.push_back (placeOf (n));
    return places;
}

/** What of the notes isn't drawn yet where it is. The project is always ahead: only painting asks
    here, and only while something moves. Places are times and rows and not pixels, so scrolling and
    zooming meanwhile disturb nothing.

    Only what a hand did here flies from one place to another, because only then is it known which note
    became which. After undo or a change by an agent, notes fade in and out in place and light up. */
class NoteMotion
{
public:
    /** What the hand is about to do: `from[i]` becomes `to[i]`. Notes that are neither are added or removed by it. */
    struct Act
    {
        std::vector<NotePlace> from, to;
        double seconds = motion::time::snap;
        bool isCut = false;                         // the pieces part for a moment
    };

    class Expected
    {
    public:
        Expected (NoteMotion& m, Act a) : owner (m)     { owner.act = std::move (a); }
        ~Expected()                                     { owner.act.reset(); }
        JUCE_DECLARE_NON_COPYABLE (Expected)
    private:
        NoteMotion& owner;
    };

    /** The next change is this one, for as long as the result is kept. */
    [[nodiscard]] Expected expect (Act a)               { return { *this, std::move (a) }; }

    /** `byHand` says that a drag or a key of this window did it, even if what became of each note isn't known. */
    void change (const NoteList& before, const NoteList& after, const PitchRows&, bool byHand);
    void clear()                                        { sprites.clear(); leaving.clear(); }
    bool isMoving() const                               { return ! sprites.empty() || ! leaving.empty(); }

    /** Start and end in ticks, a row, how large and how light it is, and pixels to the side. */
    struct Look { double start = 0, end = 0, row = 0, size = 1, light = 0, alpha = 1, aside = 0; };
    std::optional<Look> of (NotePlace) const;

    /** Goes on by a time. `paint (before, now, isLast)` is asked for each note that isn't at rest, with how it was
        painted last, and returns whether it will be painted again. */
    template <class Paint>
    void step (double seconds, double ticksPerPixel, Paint&& paint)
    {
        const auto go = [&] (Sprite& s)
        {
            const bool isLast = ! s.step (seconds, ticksPerPixel);
            if (paint (s.painted, s.look(), isLast)) s.painted = s.look();
            return isLast;
        };
        std::erase_if (sprites, [&] (auto& s) { return go (s.second); });
        std::erase_if (leaving, go);
    }

    template <class Visit> void each (Visit&& visit) const          { for (auto& [place, s] : sprites) visit (s.look()); for (auto& s : leaving) visit (s.look()); }

    /** Those that are gone, to be painted under the others. */
    template <class Visit> void eachLeaving (Visit&& visit) const   { for (auto& s : leaving) visit (s.look(), s.note); }

    static constexpr int most = 200;                    // with more changes at once, everything is at its place at once

private:
    struct Sprite
    {
        Sprite (const Note&, double row);
        motion::Glide start, end, row, size { 1.0 }, light { 0.0 }, alpha { 1.0 }, aside { 0.0 };
        Note note;
        Look painted;

        Look look() const   { return { start.value(), end.value(), row.value(), size.value(), light.value(), alpha.value(), aside.value() }; }
        bool step (double seconds, double tick);
        void shine();
    };

    std::map<NotePlace, Sprite> sprites;
    std::vector<Sprite> leaving;
    std::optional<Act> act;
};

/** What an edit of chosen notes did, seen from the lists before and after it. */
NoteMotion::Act actBetween (const NoteList& before, const NoteList& after, double seconds);
}
