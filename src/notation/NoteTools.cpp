#include "NoteTools.h"
#include "notation/Groove.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace daw::notation::tools
{
namespace
{
/** Calls a function with the first note of each chord and the one after its last. The list has to be sorted. */
template <class Function>
void forEachChord (NoteList& notes, Function&& use)
{
    for (auto first = notes.begin(); first != notes.end();)
    {
        const auto end = std::find_if (first, notes.end(), [&] (auto& n) { return n.start != first->start; });
        use (first, end);
        first = end;
    }
}

int scaledVelocity (int velocity, double by)        { return std::clamp ((int) std::lround (velocity * by), 1, 127); }
}

void quantize (NoteList& notes, const Quantize& q, Ticks patternLength)
{
    const auto grid = swing (q.swing, std::max<Ticks> (1, q.grid));

    const auto nearest = [&] (Ticks at)
    {
        // The nearest line may be the one before or after, as swing moves every second.
        const auto around = at / grid.length;
        Ticks best = std::llround (grid.played (around * grid.length));
        for (auto i : { around - 1, around + 1 })
            if (const auto line = i < 0 ? best : (Ticks) std::llround (grid.played (i * grid.length)); std::abs (line - at) < std::abs (best - at)) best = line;
        return best;
    };

    const auto moved = [&] (Ticks at) { return at + (Ticks) std::llround ((double) (nearest (at) - at) * q.strength); };

    for (auto& n : notes)
    {
        const auto end = n.start + n.length;
        auto start = moved (n.start);

        // A note just before the end belongs to the start of the next round, but moves back to the last line of this one.
        if (start >= patternLength) start = std::llround (grid.played ((patternLength - 1) / grid.length * grid.length));
        n.start = std::clamp<Ticks> (start, 0, patternLength - 1);
        if (q.movesEnds) n.length = std::max ({ moved (end) - n.start, (Ticks) std::llround ((double) grid.length * q.strength), Ticks (1) });
    }

    std::sort (notes.begin(), notes.end());
}

bool strum (NoteList& notes, Ticks time, Stroke stroke, double tilt)
{
    std::sort (notes.begin(), notes.end());
    bool isDown = stroke == Stroke::down, hasChords = false;

    forEachChord (notes, [&] (auto first, auto end)
    {
        const auto count = end - first;
        if (count < 2) return;
        hasChords = true;

        for (auto n = first; n != end; ++n)
        {
            const auto index = isDown ? end - n - 1 : n - first;
            const double place = (double) index / (double) (count - 1);
            const auto by = std::min ((Ticks) std::llround (place * (double) time), n->length - 1);
            n->start += by;
            n->length -= by;
            n->velocity = scaledVelocity (n->velocity, tilt > 0 ? 1.0 - tilt * (1.0 - place) : 1.0 + tilt * place);
        }

        if (stroke == Stroke::alternate) isDown = ! isDown;
    });

    std::sort (notes.begin(), notes.end());
    return hasChords;
}

void flam (NoteList& notes, Ticks apart, int count, double loudness)
{
    NoteList added;

    for (auto& n : notes)
        for (int i = 1; i <= count; ++i)
            if (auto grace = n; n.start >= i * apart)
            {
                grace.start -= i * apart;
                grace.length = apart;
                grace.velocity = scaledVelocity (n.velocity, loudness);
                added.push_back (grace);
            }

    notes.insert (notes.end(), added.begin(), added.end());
    std::sort (notes.begin(), notes.end());
}

void chop (NoteList& notes, Ticks length)
{
    NoteList pieces;
    length = std::max<Ticks> (1, length);

    for (auto& n : notes)
        for (Ticks at = 0; at < n.length; at += length)
        {
            auto piece = n;
            piece.start += at;
            piece.length = std::min (length, n.length - at);
            pieces.push_back (piece);
        }

    notes = std::move (pieces);
    std::sort (notes.begin(), notes.end());
}

void legato (NoteList& notes, Ticks gap, Ticks patternLength)
{
    std::sort (notes.begin(), notes.end());

    forEachChord (notes, [&] (auto first, auto end)
    {
        const auto next = end != notes.end() ? end->start - gap : patternLength;
        for (auto n = first; n != end; ++n) n->length = std::max<Ticks> (1, std::min (next, patternLength) - n->start);
    });
}

void addChords (NoteList& notes, const std::function<std::vector<int> (int)>& intervals)
{
    NoteList result;

    for (auto& n : notes)
        for (int interval : intervals (n.pitch))
        {
            auto added = n;
            added.pitch += interval;
            const bool isThere = std::any_of (result.begin(), result.end(), [&] (auto& other) { return other.start == added.start && other.pitch == added.pitch; });
            if (added.pitch >= 0 && added.pitch <= 127 && ! isThere) result.push_back (added);
        }

    notes = std::move (result);
    std::sort (notes.begin(), notes.end());
}

void humanize (NoteList& notes, const Humanize& h, Ticks patternLength)
{
    std::sort (notes.begin(), notes.end());
    std::mt19937 random (h.seed);

    // Two added together come close to the middle more often. The library's distributions differ between systems.
    const auto part = [&] { return (double) random() / 4294967296.0; };
    const auto next = [&] { const double first = part(); return first + part() - 1.0; };

    for (auto& n : notes)
    {
        n.start = std::clamp<Ticks> (n.start + std::llround (next() * (double) h.time), 0, patternLength - 1);
        n.velocity = std::clamp (n.velocity + (int) std::lround (next() * h.velocity), 1, 127);
        n.length = std::max<Ticks> (1, std::llround ((double) n.length * (1.0 + next() * h.length)));
    }

    std::sort (notes.begin(), notes.end());
}
}
