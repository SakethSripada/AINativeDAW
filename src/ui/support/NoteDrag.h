#pragma once

#include "commands/NoteCommands.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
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
        const auto done = change.update<commands::NotesSet> ({ { { Kind::pattern, pattern } }, { {}, std::move (changed) } });
        return done ? Status (Ok {}) : Status (done.error());
    }

    void commit()                                   { change.commit(); }

private:
    int pattern;
    ProjectDrag change;
    notation::ChannelNotes before;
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
