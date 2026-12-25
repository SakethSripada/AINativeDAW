#include "NoteActions.h"
#include "ui/support/NoteDrag.h"
#include "ui/support/Snap.h"

namespace daw::ui
{
bool NoteActions::canPerform (Action a) const
{
    switch (a)
    {
        case Action::paste:         return ! clipboard.empty() && pattern() != nullptr;
        case Action::selectAll:
        case Action::quantize:      return ! notes().empty();

        case Action::slideNotes:
        {
            const auto* t = workspace.scene.track (state.shown.track());
            return t != nullptr && ! t->isDrums && ! selected().empty();
        }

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
    const auto before = parts.chosen;
    edit (parts.chosen);
    auto keys = state.shown.keysOf (parts.chosen);

    // What quantizing did is worth seeing, and takes a little longer than a step to the side.
    const auto expected = state.motion.expect (actBetween (before, parts.chosen, label == "Quantize" ? motion::time::appear : motion::time::snap));
    if (setNotes (workspace, p->number, label, { { state.shown.track(), edits::join (std::move (parts)) } }) && hadSelection) workspace.selection.setNotes (std::move (keys));
}

void NoteActions::add (const juce::String& label, NoteList added, const std::optional<Growth>& growth)
{
    const auto* p = pattern();
    if (p == nullptr) return;
    NoteDrag change (workspace, p->number, label);
    if (growth) change.grow (*growth);
    std::erase_if (added, [&] (auto& n) { return n.start >= change.patternLength(); });
    if (added.empty()) return workspace.report ({ "there is no room for the notes before the end of the pattern" });

    auto keys = state.shown.keysOf (added);
    const int track = state.shown.track();
    if (const auto done = change.update ({ { track, edits::join ({ std::move (added), change.notesBefore (track) }) } }); ! done) return workspace.report (done.error());
    change.commit();
    workspace.selection.setNotes (std::move (keys));
}

void NoteActions::paste()
{
    // In the bar of the playhead if it is in the pattern or close behind it, which makes the clip longer,
    // and otherwise where the notes came from.
    auto at = workspace.positionInPattern (pattern()->number);
    std::optional<Growth> growth;

    if (const auto* clip = workspace.scene.clip (state.shown.clip()); ! at && clip != nullptr)
        if (const auto behind = workspace.transport.position() - clip->start + clip->offset; behind >= state.shown.end() && behind < 2 * state.shown.end())
        {
            auto longer = state.shown.growthTo (behind);
            if (! longer) return workspace.report (longer.error());
            growth = std::move (*longer);
            at = behind;
        }

    auto pasted = clipboard;
    for (auto& n : pasted) n.start += snap::down (at.value_or (0), state.shown.bar());
    add ("Paste notes", std::move (pasted), growth);
}

void NoteActions::perform (Action a)
{
    const auto* p = pattern();
    if (p == nullptr) return;
    const auto step = juce::jmax<Ticks> (state.step (state.shown.bar()), notation::ticksPerBeat / 16), length = p->length;
    const auto chosen = [&] { return edits::take (notes(), selected()).chosen; };

    // Folded to the key, up and down go to the next pitch of the scale.
    const auto shiftRows = [&] (int rows)
    {
        change ("Move notes", [&] (NoteList& list) { state.rows.raise (list, rows); });

        const auto now = chosen();
        const auto highest = std::max_element (now.begin(), now.end(), [] (auto& a, auto& b) { return a.pitch < b.pitch; });
        if (highest != now.end() && state.playsNotes && ! workspace.transport.isPlaying()) workspace.transport.audition (state.shown.track(), highest->pitch, highest->velocity);
    };

    switch (a)
    {
        case Action::cut:
        case Action::copy:
        {
            clipboard = chosen();
            const auto bar = snap::down (clipboard.front().start, state.shown.bar());
            for (auto& n : clipboard) n.start -= bar;
            if (a == Action::cut) perform (Action::remove);
            break;
        }

        case Action::duplicate:
        {
            auto copies = chosen();
            Ticks first = copies.front().start, last = 0;
            for (auto& n : copies) last = std::max (last, n.start + n.length);
            const auto unit = last - first <= notation::ticksPerBeat ? notation::ticksPerBeat : state.shown.bar();
            for (auto& n : copies) n.start += snap::up (last - first, unit);
            add ("Duplicate notes", std::move (copies));
            break;
        }

        case Action::remove:
        {
            auto kept = edits::take (notes(), selected()).others;
            if (setNotes (workspace, p->number, "Delete notes", { { state.shown.track(), std::move (kept) } }))
                workspace.selection.setNotes ({});

            break;
        }

        case Action::muteSelection:
        {
            const auto now = chosen();
            const bool mute = std::any_of (now.begin(), now.end(), [] (auto& n) { return ! n.mute; });
            change (mute ? "Mute notes" : "Unmute notes", [=] (NoteList& list) { for (auto& n : list) n.mute = mute; });
            break;
        }

        case Action::slideNotes:
        {
            const auto now = chosen();
            const bool shouldSlide = std::any_of (now.begin(), now.end(), [] (auto& n) { return ! n.slide; });
            auto all = notes();
            const int left = edits::setSlide (all, selected(), shouldSlide);
            if (left == (int) now.size()) return workspace.report ({ "a slide bends the note before it, and there is none close enough" });
            const auto keys = selected();
            if (setNotes (workspace, p->number, shouldSlide ? "Slide notes" : "Notes instead of slides", { { state.shown.track(), std::move (all) } })) workspace.selection.setNotes (keys);
            break;
        }

        case Action::paste:         paste(); break;
        case Action::selectAll:     workspace.selection.setNotes (state.shown.keysOf (notes())); break;
        case Action::selectNone:    workspace.selection.setNotes ({}); break;
        case Action::nudgeLeft:     change ("Move notes", [=] (NoteList& list) { edits::move (list, -step, 0, length, step); }); break;
        case Action::nudgeRight:    change ("Move notes", [=] (NoteList& list) { edits::move (list, step, 0, length, step); }); break;
        case Action::nudgeUp:       shiftRows (1); break;
        case Action::nudgeDown:     shiftRows (-1); break;
        case Action::octaveUp:      change ("Octave up", [=] (NoteList& list) { edits::move (list, 0, 12, length, step); }); break;
        case Action::octaveDown:    change ("Octave down", [=] (NoteList& list) { edits::move (list, 0, -12, length, step); }); break;
        case Action::shorter:       change ("Note length", [=] (NoteList& list) { edits::resize (list, -step, true, step, length); }); break;
        case Action::longer:        change ("Note length", [=] (NoteList& list) { edits::resize (list, step, true, step, length); }); break;
        case Action::quantize:      change ("Quantize", [=] (NoteList& list) { edits::quantize (list, step, length); }); break;
        default: break;
    }
}
}
