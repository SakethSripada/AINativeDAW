#include "NoteActions.h"
#include "ui/support/NoteDrag.h"
#include "ui/support/Snap.h"

namespace daw::ui
{
const NoteList& NoteActions::notes() const
{
    static const NoteList none;
    const auto* p = pattern();
    if (p == nullptr) return none;
    const auto lane = p->notes.find (state.channel);
    return lane != p->notes.end() ? lane->second : none;
}

bool NoteActions::canPerform (Action a) const
{
    switch (a)
    {
        case Action::paste:         return ! clipboard.empty() && pattern() != nullptr;
        case Action::selectAll:
        case Action::quantise:      return ! notes().empty();

        case Action::cut:
        case Action::copy:
        case Action::duplicate:
        case Action::remove:
        case Action::selectNone:
        case Action::muteSelection:
        case Action::nudgeLeft:
        case Action::nudgeRight:
        case Action::nudgeUp:
        case Action::nudgeDown:
        case Action::octaveUp:
        case Action::octaveDown:
        case Action::shorter:
        case Action::longer:        return ! selected().empty();

        default:                    return false;
    }
}

void NoteActions::change (const juce::String& label, const std::function<void (NoteList&)>& edit)
{
    const auto* p = pattern();
    if (p == nullptr) return;
    auto parts = edits::take (notes(), selected());
    const bool hadSelection = ! parts.chosen.empty();
    if (! hadSelection) std::swap (parts.chosen, parts.others);
    edit (parts.chosen);
    auto keys = edits::keysOf (parts.chosen, workspace.selection.pattern(), state.channel);
    if (setNotes (workspace, p->number, label, { { state.channel, edits::join (std::move (parts)) } }) && hadSelection) workspace.selection.setNotes (std::move (keys));
}

void NoteActions::add (const juce::String& label, NoteList added)
{
    const auto* p = pattern();
    if (p == nullptr) return;
    std::erase_if (added, [&] (auto& n) { return n.start >= p->length; });
    if (added.empty()) return workspace.report ({ "there is no room for the notes before the end of the pattern" });
    auto keys = edits::keysOf (added, workspace.selection.pattern(), state.channel);
    if (setNotes (workspace, p->number, label, { { state.channel, edits::join ({ std::move (added), notes() }) } })) workspace.selection.setNotes (std::move (keys));
}

void NoteActions::paste()
{
    // At the playhead while it is in the pattern, otherwise where the notes came from.
    const auto* p = pattern();
    const auto at = snap::down (workspace.positionInPattern (p->number).value_or (0), workspace.scene.barIn (workspace.selection.pattern()));
    auto pasted = clipboard;
    for (auto& n : pasted) n.start += at;
    add ("Paste notes", std::move (pasted));
}

void NoteActions::perform (Action a)
{
    const auto* p = pattern();
    if (p == nullptr) return;
    const auto step = juce::jmax<Ticks> (state.step (workspace.scene.barIn (p->number)), notation::ticksPerBeat / 16), length = p->length;
    const auto chosen = [&] { return edits::take (notes(), selected()).chosen; };

    // Folded to the key, up and down go to the next pitch of the scale.
    const auto shiftRows = [&] (int rows)
    {
        change ("Move notes", [&] (NoteList& list)
        {
            if (! state.isFolded) return edits::move (list, 0, rows, length);
            for (auto& n : list) n.pitch = state.rows.above (n.pitch, rows);
        });

        if (const auto now = chosen(); ! now.empty()) workspace.transport.audition (state.channel, now.back().pitch, now.back().velocity);
    };

    switch (a)
    {
        case Action::cut:
        case Action::copy:
        {
            clipboard = chosen();
            const auto bar = snap::down (clipboard.front().start, workspace.scene.barIn (workspace.selection.pattern()));
            for (auto& n : clipboard) n.start -= bar;
            if (a == Action::cut) perform (Action::remove);
            break;
        }

        case Action::duplicate:
        {
            auto copies = chosen();
            Ticks first = copies.front().start, last = 0;
            for (auto& n : copies) last = std::max (last, n.start + n.length);
            const auto unit = last - first <= notation::ticksPerBeat ? notation::ticksPerBeat : workspace.scene.barIn (workspace.selection.pattern());
            for (auto& n : copies) n.start += snap::up (last - first, unit);
            add ("Duplicate notes", std::move (copies));
            break;
        }

        case Action::remove:
        {
            auto kept = edits::take (notes(), selected()).others;
            if (setNotes (workspace, p->number, "Delete notes", { { state.channel, std::move (kept) } }))
            {
                workspace.selection.setNotes ({});
                workspace.hints.noteRemoved();
            }

            break;
        }

        case Action::muteSelection:
        {
            const auto now = chosen();
            const bool mute = std::any_of (now.begin(), now.end(), [] (auto& n) { return ! n.mute; });
            change (mute ? "Mute notes" : "Unmute notes", [=] (NoteList& list) { for (auto& n : list) n.mute = mute; });
            break;
        }

        case Action::paste:         paste(); break;
        case Action::selectAll:     workspace.selection.setNotes (edits::keysOf (notes(), workspace.selection.pattern(), state.channel)); break;
        case Action::selectNone:    workspace.selection.setNotes ({}); break;
        case Action::nudgeLeft:     change ("Move notes", [=] (NoteList& list) { edits::move (list, -step, 0, length); }); break;
        case Action::nudgeRight:    change ("Move notes", [=] (NoteList& list) { edits::move (list, step, 0, length); }); break;
        case Action::nudgeUp:       shiftRows (1); break;
        case Action::nudgeDown:     shiftRows (-1); break;
        case Action::octaveUp:      change ("Octave up", [=] (NoteList& list) { edits::move (list, 0, 12, length); }); break;
        case Action::octaveDown:    change ("Octave down", [=] (NoteList& list) { edits::move (list, 0, -12, length); }); break;
        case Action::shorter:       change ("Note length", [=] (NoteList& list) { edits::resize (list, -step, true, step, length); }); break;
        case Action::longer:        change ("Note length", [=] (NoteList& list) { edits::resize (list, step, true, step, length); }); break;
        case Action::quantise:      change ("Quantise", [=] (NoteList& list) { edits::quantise (list, step, length); }); break;
        default: break;
    }
}
}
