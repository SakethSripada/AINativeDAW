#pragma once

#include "commands/ClipCommands.h"
#include "commands/NoteCommands.h"
#include "commands/PatternCommands.h"
#include "commands/Properties.h"
#include "ui/support/ShownNotes.h"

namespace daw::ui
{
/** Several commands as one, for a gesture: each of its updates replaces the one before it. */
struct WriteNotes
{
    struct Args
    {
        int pattern = 0;
        std::optional<Growth> growth;
        notation::ChannelNotes notes;
        std::optional<NewClip> added {};            // which the first note makes, instead of the pattern
    };
    using Out = Ok;

    static Result<Out> run (commands::Transaction& t, const Args& a)
    {
        if (a.added) return add (t, a);
        const Ref pattern { Kind::pattern, a.pattern };

        if (a.growth)
        {
            const auto length = commands::findProperty (t.project, pattern, "len");
            if (! length) return length.error();
            if (const auto done = commands::setProperty (t, pattern, *length, notation::printTicks (a.growth->length)); ! done) return done.error();

            if (a.growth->clip != 0)
                if (const auto done = commands::ClipTrim::run (t, { { a.growth->clip }, {}, t.project.toPosition (a.growth->clipEnd) }); ! done) return done.error();
        }

        return commands::NotesSet::run (t, { { pattern }, { {}, a.notes } });
    }

private:
    static Result<Out> add (commands::Transaction& t, const Args& a)
    {
        if (std::all_of (a.notes.begin(), a.notes.end(), [] (auto& lane) { return lane.second.empty(); })) return Ok {};
        const auto& c = *a.added;
        const auto loop = a.growth ? a.growth->length : c.loop, end = a.growth && a.growth->clip != 0 ? a.growth->clipEnd : c.end();
        const auto made = commands::ClipAdd::run (t, { { c.track }, t.project.toPosition (c.start), commands::Beats { end - c.start }, commands::Notes { {}, a.notes }, {}, commands::Beats { loop } });
        return made ? Result<Out> (Ok {}) : Result<Out> (made.error());
    }
};

/** A drag that changes the notes of one pattern, or makes the new clip of the editors with them. Notes are worked out from how they were
    when it began, so going back to the start of the drag changes nothing. */
class NoteDrag
{
public:
    NoteDrag (Workspace& w, int patternNumber, const juce::String& label) : pattern (patternNumber), change (w, label)
    {
        if (const auto* p = w.scene.pattern (pattern))
        {
            before = p->notes;
            length = p->length;
        }
        if (pattern == newNumber) added = w.target().added;
    }

    /** Makes the pattern longer, or only its clip. The new part begins with what was repeated there, so the song
        sounds as before. */
    void grow (const Growth& g)
    {
        if (g.length > length)
            for (auto& [channel, notes] : before) notes = edits::repeated (notes, length, g.length);
        growth = g;
        length = g.length;
    }

    const std::vector<notation::Note>& notesBefore (int channel) const
    {
        static const std::vector<notation::Note> none;
        const auto found = before.find (channel);
        return found != before.end() ? found->second : none;
    }

    Ticks patternLength() const                     { return length; }

    /** Takes the whole contents of each channel that differs from the beginning. */
    Status update (notation::ChannelNotes changed)
    {
        if (growth)
            for (auto& [channel, notes] : before) changed.try_emplace (channel, notes);
        const auto done = change.update<WriteNotes> ({ pattern, growth, std::move (changed), added });
        return done ? Status (Ok {}) : Status (done.error());
    }

    void commit()                                   { change.commit(); }

private:
    int pattern;
    ProjectDrag change;
    notation::ChannelNotes before;
    std::optional<Growth> growth;
    std::optional<NewClip> added;
    Ticks length = 0;
};

/** Replaces notes in one step, for menus and keys. */
inline bool setNotes (Workspace& w, int pattern, const juce::String& label, notation::ChannelNotes notes)
{
    NoteDrag drag (w, pattern, label);
    const auto status = drag.update (std::move (notes));
    if (! status) w.report (status.error()); else drag.commit();
    return (bool) status;
}
}
