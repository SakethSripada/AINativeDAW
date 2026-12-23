#include "Marks.h"

namespace daw::ui
{
namespace
{
using notation::Note;
using Type = Marks::Type;

bool isSamePlace (const ClipItem& a, const ClipItem& b)     { return a.start == b.start && a.length == b.length && a.offset == b.offset && a.mute == b.mute; }

const std::vector<Note>& lane (const PatternItem* p, int channel)
{
    static const std::vector<Note> none;
    if (p == nullptr) return none;
    const auto found = p->notes.find (channel);
    return found != p->notes.end() ? found->second : none;
}

const Note* noteAt (const std::vector<Note>& notes, const Note& like)
{
    const auto n = std::find_if (notes.begin(), notes.end(), [&] (auto& x) { return x.start == like.start && x.pitch == like.pitch; });
    return n != notes.end() ? &*n : nullptr;
}

/** Whether the ticked parts alone lead to the same note, or to its absence. */
bool isChosen (const std::vector<Note>& chosen, const Marks::NoteMark& m)
{
    const auto* n = noteAt (chosen, m.shown());
    return m.type == Type::removed ? n == nullptr : n != nullptr && *n == m.after;
}

Marks::NoteMarks compare (const PatternItem& before, const PatternItem& after, const PatternItem* chosen)
{
    Marks::NoteMarks result;
    std::set<int> channels;
    for (auto* p : { &before, &after }) for (auto& [channel, notes] : p->notes) channels.insert (channel);

    for (int channel : channels)
    {
        const auto &old = lane (&before, channel), &next = lane (&after, channel);
        if (old == next) continue;
        auto& marks = result[channel];

        for (auto& n : next)
        {
            const auto* was = noteAt (old, n);
            if (was != nullptr && *was == n) continue;
            marks.push_back ({ was == nullptr ? Type::added : Type::changed, was == nullptr ? Note() : *was, n });
        }

        for (auto& n : old) if (noteAt (next, n) == nullptr) marks.push_back ({ Type::removed, n, {} });
        for (auto& m : marks) m.isChosen = isChosen (lane (chosen, channel), m);
    }

    return result;
}
}

Marks Marks::between (const Scene& now, const Scene& proposed, const Scene& chosen)
{
    Marks marks;

    for (auto& p : now.patternList())
        if (const auto* after = proposed.pattern (p.number))
            if (auto notes = compare (p, *after, chosen.pattern (p.number)); ! notes.empty()) marks.patterns.emplace (p.number, std::move (notes));

    const auto nameOf = [] (const Scene& scene, const ClipItem& c) { const auto* p = scene.pattern (c.pattern); return p != nullptr ? p->name : juce::String(); };

    for (auto& after : proposed.clipList())
    {
        const auto* before = now.clip (after.number);
        const auto* ticked = chosen.clip (after.number);

        if (before == nullptr)
        {
            // Leaving out a part gives later objects other numbers, so a new clip is known by its place.
            const bool isIn = std::any_of (chosen.clipList().begin(), chosen.clipList().end(), [&] (auto& c) { return now.clip (c.number) == nullptr && isSamePlace (c, after) && nameOf (chosen, c) == nameOf (proposed, after); });
            marks.clips.push_back ({ Type::added, {}, after, nameOf (proposed, after), isIn });
            continue;
        }

        const bool hasOtherPattern = before->pattern != after.pattern, hasOtherNotes = marks.patterns.count (after.pattern) != 0;
        if (isSamePlace (*before, after) && ! hasOtherPattern && ! hasOtherNotes) continue;

        bool isIn = ticked != nullptr && isSamePlace (*ticked, after) && (ticked->pattern != before->pattern) == hasOtherPattern;

        if (hasOtherNotes && ! hasOtherPattern)
            for (auto& [channel, notes] : marks.patterns.at (after.pattern))
                isIn = isIn && std::any_of (notes.begin(), notes.end(), [] (auto& n) { return n.isChosen; });

        marks.clips.push_back ({ Type::changed, *before, after, nameOf (proposed, after), isIn });

        if (hasOtherPattern)
            if (const auto *old = now.pattern (before->pattern), *next = proposed.pattern (after.pattern); old != nullptr && next != nullptr)
                if (auto notes = compare (*old, *next, ticked != nullptr ? chosen.pattern (ticked->pattern) : nullptr); ! notes.empty()) marks.variations.emplace (after.number, std::move (notes));
    }

    for (auto& before : now.clipList())
        if (proposed.clip (before.number) == nullptr) marks.clips.push_back ({ Type::removed, before, {}, nameOf (now, before), chosen.clip (before.number) == nullptr });

    for (auto& m : marks.clips)
    {
        const auto& c = m.shown();
        if (! marks.range) marks.range = TimeRange { c.start, c.end() };
        marks.range = TimeRange { std::min (marks.range->start, c.start), std::max (marks.range->end, c.end()) };
    }

    return marks;
}

const Marks::NoteMarks* Marks::notesIn (int pattern, const Selection& selection) const
{
    for (auto& [clip, notes] : variations)
        if (selection.hasClip (clip))
            for (auto& m : clips)
                if (m.after.number == clip && m.before.pattern == pattern) return &notes;

    const auto found = patterns.find (pattern);
    return found != patterns.end() ? &found->second : nullptr;
}
}
