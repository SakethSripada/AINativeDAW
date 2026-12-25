#include "NoteEdits.h"
#include "ui/support/Snap.h"

namespace daw::ui
{
namespace
{
bool isBefore (const Note& a, const Note& b)        { return std::pair (a.start, a.pitch) < std::pair (b.start, b.pitch); }
}

namespace edits
{
NoteList tidy (NoteList notes)
{
    if (! std::is_sorted (notes.begin(), notes.end(), isBefore)) std::stable_sort (notes.begin(), notes.end(), isBefore);

    // Of those at one place the last is kept, which is the first from behind.
    const auto first = std::unique (notes.rbegin(), notes.rend(), [] (auto& a, auto& b) { return a.start == b.start && a.pitch == b.pitch; });
    notes.erase (notes.begin(), first.base());
    return notes;
}

Parts take (const NoteList& notes, std::span<const NoteKey> keys)
{
    std::vector<std::pair<Ticks, int>> places;
    for (auto& k : keys) places.emplace_back (k.start, k.pitch);
    std::sort (places.begin(), places.end());

    Parts parts;
    for (auto& n : notes) (std::binary_search (places.begin(), places.end(), std::pair (n.start, n.pitch)) ? parts.chosen : parts.others).push_back (n);

    return parts;
}

NoteList join (Parts parts)
{
    parts.others.insert (parts.others.end(), parts.chosen.begin(), parts.chosen.end());
    return tidy (std::move (parts.others));
}

Ticks move (NoteList& chosen, Ticks by, int semitones, Ticks patternLength, Ticks grid)
{
    const auto last = snap::down (patternLength - 1, grid > 0 ? grid : notation::ticksPerBeat / 16);

    for (auto& n : chosen)
    {
        by = std::clamp (by, -n.start, std::max<Ticks> (0, last - n.start));        // one that is behind it already may stay
        semitones = std::clamp (semitones, -n.pitch, 127 - n.pitch);
    }

    for (auto& n : chosen)
    {
        n.start += by;
        n.pitch += semitones;
    }

    return by;
}

void resize (NoteList& chosen, Ticks by, bool isEnd, Ticks shortest, Ticks patternLength)
{
    for (auto& n : chosen)
    {
        const auto least = std::min (shortest, n.length);

        if (isEnd)
        {
            n.length = std::clamp (n.length + by, least, std::max (least, patternLength - n.start));
        }
        else
        {
            const auto moved = std::clamp (by, -n.start, n.length - least);
            n.start += moved;
            n.length -= moved;
        }
    }
}

int setSlide (NoteList& all, std::span<const NoteKey> keys, bool shouldSlide)
{
    constexpr Ticks farthest = notation::ticksPerBeat;      // that a note is held to reach its slide
    std::vector<Note*> changed;
    for (auto& n : all) if (n.slide != shouldSlide && ! take ({ n }, keys).chosen.empty()) changed.push_back (&n);
    std::ranges::sort (changed, {}, &Note::start);
    if (! shouldSlide) std::ranges::reverse (changed);
    int left = 0;

    for (auto* slide : changed)
    {
        const auto start = slide->start, end = start + slide->length;
        std::vector<Note*> sounding;
        Note* last = nullptr;

        for (auto& n : all)
        {
            if (&n == slide || n.slide || n.mute || n.start >= start) continue;
            if (n.start + n.length > start) sounding.push_back (&n);
            else if (last == nullptr || n.start + n.length > last->start + last->length) last = &n;
        }

        if (! shouldSlide)
        {
            slide->slide = false;
            for (auto* n : sounding) if (n->start + n->length == end) n->length = start - n->start;
            continue;
        }

        if (sounding.empty() && last != nullptr && start - last->start - last->length <= farthest) sounding.push_back (last);
        if (sounding.empty()) { ++left; continue; }
        slide->slide = true;
        for (auto* n : sounding) n->length = std::max (n->length, end - n->start);
    }

    return left;
}

std::vector<int> bentBy (const NoteList& all, const Note& slide)
{
    std::vector<int> pitches;
    for (auto& n : all)
    {
        if (n.slide || n.mute || n.start > slide.start || n.start + n.length <= slide.start) continue;
        const Note* before = &n;                            // or the last slide that has bent it already
        for (auto& s : all) if (s.slide && ! s.mute && s.start >= n.start && s.start < slide.start && (before == &n || s.start >= before->start)) before = &s;
        if (std::ranges::find (pitches, before->pitch) == pitches.end()) pitches.push_back (before->pitch);
    }
    return pitches;
}

void quantize (NoteList& chosen, Ticks grid, Ticks patternLength)
{
    for (auto& n : chosen)
    {
        n.start = snap::nearest (n.start, grid);
        if (n.start >= patternLength) n.start = snap::down (patternLength - 1, grid);
    }
}

Ticks cutPlace (const Note& n, Ticks at, Ticks grid)
{
    const auto end = n.start + n.length;
    const auto isInside = [&] (Ticks t) { return t > n.start && t < end; };
    if (const auto place = snap::nearest (at, grid); isInside (place)) return place;
    if (const auto after = snap::up (n.start + 1, grid); grid > 0 && isInside (after)) return after < at ? snap::down (end - 1, grid) : after;
    return std::clamp (at, n.start + 1, std::max (n.start + 1, end - 1));
}

void cut (NoteList& notes, const NoteKey& key, Ticks at)
{
    const auto n = std::find_if (notes.begin(), notes.end(), [&] (auto& i) { return i.start == key.start && i.pitch == key.pitch; });
    if (n == notes.end() || at <= n->start || at >= n->start + n->length) return;
    auto second = *n;
    second.start = at;
    second.length = n->start + n->length - at;
    n->length = at - n->start;
    notes.push_back (second);
    notes = tidy (std::move (notes));
}

bool isTaken (const NoteList& notes, int pitch, Ticks step, Ticks length)
{
    return std::any_of (notes.begin(), notes.end(), [&] (auto& n) { return n.pitch == pitch && n.start < step + length && n.start + n.length > step; });
}

NoteList repeated (const NoteList& notes, Ticks length, Ticks longer)
{
    NoteList all;
    for (Ticks from = 0; length > 0 && from < longer; from += length)
        for (auto n : notes)
        {
            if (n.start >= length) continue;
            // A round ends what still sounds, so the copies may not run into the next one.
            n.length = std::min (n.length, length - n.start);
            n.start += from;
            if (n.start < longer) all.push_back (n);
        }

    std::sort (all.begin(), all.end());
    return all;
}

Ticks lengthToReach (Ticks at, Ticks length, Ticks clipLength)
{
    auto longer = std::max<Ticks> (1, length);
    while (longer <= at) longer *= 2;
    return clipLength > at && clipLength < longer && length > 0 && clipLength % length == 0 ? clipLength : longer;
}

std::vector<NoteKey> keysOf (const NoteList& notes, int pattern, int channel)
{
    std::vector<NoteKey> keys;
    for (auto& n : notes) keys.push_back ({ pattern, channel, n.start, n.pitch });
    return keys;
}
}

//==============================================================================
namespace steps
{
int indexOf (Ticks start, Ticks step)
{
    // The last hit of a roll of eight must stay in its step, so the allowance is small.
    return (int) ((start + step / 16) / step);
}

std::vector<StepCell> cells (const NoteList& notes, Ticks step, Ticks patternLength)
{
    std::vector<StepCell> row ((std::size_t) ((patternLength + step - 1) / step));

    for (auto& n : notes)
    {
        const auto index = (std::size_t) indexOf (n.start, step);
        if (index >= row.size()) continue;
        auto& cell = row[index];
        cell.mute = n.mute && (cell.count == 0 || cell.mute);
        ++cell.count;
        cell.velocity = std::max (cell.velocity, n.velocity);
    }

    return row;
}

bool isMelodic (const NoteList& notes)
{
    return std::any_of (notes.begin(), notes.end(), [&] (auto& n) { return n.pitch != notes.front().pitch; });
}

NoteList without (NoteList notes, int index, Ticks step)
{
    std::erase_if (notes, [=] (auto& n) { return indexOf (n.start, step) == index; });
    return notes;
}

NoteList atPitch (const NoteList& all, std::optional<int> pitch)
{
    if (! pitch) return all;
    NoteList found;
    for (auto& n : all) if (n.pitch == *pitch) found.push_back (n);
    return found;
}

NoteList withPitch (const NoteList& all, std::optional<int> pitch, NoteList changed)
{
    if (! pitch) return changed;
    for (auto& n : all) if (n.pitch != *pitch) changed.push_back (n);
    return edits::tidy (std::move (changed));
}

NoteList with (NoteList notes, int index, Ticks step, int pitch, int velocity)
{
    Note n;
    n.start = index * step;
    n.length = step;
    n.pitch = pitch;
    n.velocity = velocity;
    notes.push_back (n);
    return edits::tidy (std::move (notes));
}

NoteList withVelocity (NoteList notes, int index, Ticks step, int velocity)
{
    for (auto& n : notes) if (indexOf (n.start, step) == index) n.velocity = std::clamp (velocity, 1, 127);
    return notes;
}

int nextRepeat (int count)
{
    for (int option : { 2, 3, 4, 6, 8 }) if (option > count) return option;
    return 1;
}

NoteList withRepeats (NoteList notes, int index, Ticks step, int count)
{
    const auto first = std::find_if (notes.begin(), notes.end(), [=] (auto& n) { return indexOf (n.start, step) == index; });
    if (first == notes.end()) return notes;
    auto hit = *first;
    notes = without (std::move (notes), index, step);

    for (int i = 0; i < count; ++i)
    {
        hit.start = index * step + i * step / count;
        hit.length = step / count;
        notes.push_back (hit);
    }

    return edits::tidy (std::move (notes));
}

NoteList filled (int every, Ticks step, Ticks patternLength, int pitch, int velocity)
{
    NoteList notes;
    for (int i = 0; i * step < patternLength; i += every) notes = with (std::move (notes), i, step, pitch, velocity);
    return notes;
}

NoteList rotated (NoteList notes, Ticks by, Ticks patternLength)
{
    for (auto& n : notes) n.start = ((n.start + by) % patternLength + patternLength) % patternLength;
    return edits::tidy (std::move (notes));
}
}
}
