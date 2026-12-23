#pragma once

#include "ui/support/Scene.h"
#include "ui/support/Selection.h"

namespace daw::ui
{
/** What a proposal would do to the clips and notes on screen, found by comparing the project
    with a copy that has the proposal in it. Views draw these over their own content. */
struct Marks
{
    enum class Type { added, changed, removed };

    struct ClipMark
    {
        Type type = Type::changed;
        ClipItem before, after;             // only the one that exists for added and removed
        juce::String name;                  // of the pattern
        bool isChosen = true;               // whether its part of the proposal is ticked

        const ClipItem& shown() const       { return type == Type::removed ? before : after; }
        bool hasMoved() const               { return type == Type::changed && (before.start != after.start || before.length != after.length); }
    };

    struct NoteMark
    {
        Type type = Type::changed;
        notation::Note before, after;
        bool isChosen = true;

        const notation::Note& shown() const { return type == Type::removed ? before : after; }
    };

    using NoteMarks = std::map<int, std::vector<NoteMark>>;     // by channel

    std::vector<ClipMark> clips;
    std::map<int, NoteMarks> patterns;                          // by the pattern that changes
    std::map<int, NoteMarks> variations;                        // by the clip that gets a pattern of its own
    std::optional<TimeRange> range;                             // everything that is affected

    /** Chosen is the project with only the ticked parts in it. */
    static Marks between (const Scene& now, const Scene& proposed, const Scene& chosen);

    /** For an editor that shows a pattern. If a selected clip would get a changed copy of the
        pattern, those are the notes that matter. Null if nothing changes. */
    const NoteMarks* notesIn (int pattern, const Selection&) const;
};
}
