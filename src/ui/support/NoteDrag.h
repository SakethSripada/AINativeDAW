#pragma once

#include "commands/ClipCommands.h"
#include "commands/NoteCommands.h"
#include "commands/Properties.h"
#include "ui/support/ShownNotes.h"

namespace daw::ui
{
/** Several commands as one, for a gesture: each of its updates replaces the one before it. */
struct WriteNotes
{
    struct Args { int pattern = 0; std::optional<Growth> growth; notation::ChannelNotes notes; };
    using Out = Ok;

    static Result<Out> run (commands::Transaction& t, const Args& a)
    {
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
};

/** A drag that changes the notes of one pattern. Notes are worked out from how they were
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
        const auto done = change.update<WriteNotes> ({ pattern, growth, std::move (changed) });
        return done ? Status (Ok {}) : Status (done.error());
    }

    void commit()                                   { change.commit(); }

private:
    int pattern;
    ProjectDrag change;
    notation::ChannelNotes before;
    std::optional<Growth> growth;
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
