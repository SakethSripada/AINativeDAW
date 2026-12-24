#include "NoteMotion.h"
#include "ui/notes/NotesState.h"

namespace daw::ui
{
NoteMotion::Sprite::Sprite (const Note& n, double r)
    : start ((double) n.start), end ((double) (n.start + n.length)), row (r), note (n), painted (look()) {}

bool NoteMotion::Sprite::step (double s, double tick)
{
    bool moves = start.step (s, tick * 0.25);
    moves |= end.step (s, tick * 0.25);
    moves |= row.step (s, 0.015);
    moves |= size.step (s, 0.01);
    moves |= light.step (s, 0.02);
    moves |= alpha.step (s, 0.02);
    moves |= aside.step (s, 0.1);
    return moves;
}

void NoteMotion::Sprite::shine()
{
    light.jump (1.0);
    light.fadeTo (0.0, 2.0 * motion::time::appear);
}

std::optional<NoteMotion::Look> NoteMotion::of (NotePlace p) const
{
    const auto s = sprites.find (p);
    return s != sprites.end() ? std::optional (s->second.look()) : std::nullopt;
}

void NoteMotion::change (const NoteList& before, const NoteList& after, const PitchRows& rows, bool byHand)
{
    using namespace motion;
    const auto find = [] (const NoteList& list, NotePlace p) -> const Note*
    {
        const auto n = std::lower_bound (list.begin(), list.end(), p, [] (auto& a, auto& b) { return placeOf (a) < b; });
        return n != list.end() && placeOf (*n) == p ? &*n : nullptr;
    };

    byHand = byHand || act;
    const auto done = act.value_or (Act {});
    const auto &from = done.from, &to = done.to;
    if (from.size() > (std::size_t) most) return clear();
    const std::set<NotePlace> moving (from.begin(), from.end()), arriving (to.begin(), to.end());

    std::vector<const Note*> added, removed, altered;
    for (auto& n : after)
        if (! arriving.contains (placeOf (n)))
        {
            const auto* old = find (before, placeOf (n));
            if (old == nullptr) added.push_back (&n);
            else if (*old != n) altered.push_back (&n);
        }
    for (auto& n : before)      // or another has landed on it
        if (! moving.contains (placeOf (n)) && (arriving.contains (placeOf (n)) || find (after, placeOf (n)) == nullptr)) removed.push_back (&n);

    if (added.size() + removed.size() + altered.size() + from.size() > (std::size_t) most) return clear();

    const auto spriteFor = [&] (const Note& n) { return Sprite (n, rows.rowOf (n.pitch)); };
    const auto take = [&] (NotePlace p) -> std::optional<Sprite>
    {
        if (const auto s = sprites.find (p); s != sprites.end()) return std::move (sprites.extract (s).mapped());
        if (const auto* n = find (before, p)) return spriteFor (*n);
        return {};
    };
    const auto put = [&] (const Note& n, Sprite s)
    {
        s.note = n;
        sprites.insert_or_assign (placeOf (n), std::move (s));
    };

    // All are taken before any is put back: when a chord moves, one lands where another was.
    std::vector<std::optional<Sprite>> moved;
    for (const auto p : from) moved.push_back (take (p));

    const auto leave = [&] (std::optional<Sprite> s)
    {
        if (! s) return;
        if (byHand) s->size.to (0.7, time::vanish);
        s->alpha.fadeTo (0.0, time::vanish);
        leaving.push_back (std::move (*s));
    };
    for (const auto* n : removed) leave (take (placeOf (*n)));

    for (std::size_t i = 0; i < moved.size(); ++i)
        if (const auto* n = find (after, to[i]); n == nullptr) leave (std::move (moved[i]));        // a note that was added and is taken back
        else if (moved[i])
        {
            auto& s = *moved[i];
            s.start.to ((double) n->start, done.seconds);
            s.end.to ((double) (n->start + n->length), done.seconds);
            s.row.to (rows.rowOf (n->pitch), done.seconds);
            put (*n, std::move (s));
        }

    // The pieces of a cut note stand apart by two pixels and close again.
    const auto part = [] (Sprite& s, double by)
    {
        s.aside.jump (by);
        s.aside.to (0.0, time::appear);
    };

    for (const auto* n : added)
    {
        auto s = spriteFor (*n);
        if (byHand && done.isCut) part (s, 1.0);
        else
        {
            if (byHand && ! isReduced) { s.size.jump (0.72); s.size.to (1.0, time::appear); }
            if (! byHand) { s.alpha.jump (0.0); s.alpha.fadeTo (1.0, time::appear); }
            s.shine();
        }
        put (*n, std::move (s));
    }

    for (const auto* n : altered)
    {
        auto s = take (placeOf (*n));
        const auto end = (double) (n->start + n->length);
        if (byHand && done.isCut) { s->end.jump (end); part (*s, -1.0); }
        else if (byHand)          s->end.to (end, done.seconds);
        else                      { s->end.jump (end); s->shine(); }
        put (*n, std::move (*s));
    }
}

NoteMotion::Act actBetween (const NoteList& before, const NoteList& after, double seconds)
{
    if (before.size() != after.size()) return { {}, {}, seconds };

    // An edit that keeps the pitches may have sorted the notes anew, but those of a pitch stay in their order.
    // One that changes them leaves each note at its place in the list.
    const auto byPitch = [] (const NoteList& list)
    {
        auto places = placesOf (list);
        std::sort (places.begin(), places.end(), [] (auto& a, auto& b) { return std::pair (a.pitch, a.start) < std::pair (b.pitch, b.start); });
        return places;
    };
    auto from = byPitch (before), to = byPitch (after);
    const bool keepsPitches = std::equal (from.begin(), from.end(), to.begin(), [] (auto& a, auto& b) { return a.pitch == b.pitch; });
    if (keepsPitches) return { std::move (from), std::move (to), seconds };
    return { placesOf (before), placesOf (after), seconds };
}
}
