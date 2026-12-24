#include "ClipActions.h"
#include "commands/ClipCommands.h"
#include "commands/PatternCommands.h"
#include "commands/Properties.h"
#include "base/Text.h"
#include "ui/support/Snap.h"

namespace daw::ui
{
std::vector<const ClipItem*> ClipActions::selected() const
{
    std::vector<const ClipItem*> clips;
    for (int n : workspace.selection.clips()) if (const auto* c = workspace.scene.clip (n)) clips.push_back (c);
    return clips;
}

std::vector<ClipRef> ClipActions::refs() const
{
    std::vector<ClipRef> list;
    for (auto* c : selected()) list.push_back ({ c->number });
    return list;
}

std::optional<TimeRange> ClipActions::extent() const
{
    const auto clips = selected();
    if (clips.empty()) return {};
    TimeRange range { clips.front()->start, clips.front()->end() };

    for (auto* c : clips)
    {
        range.start = std::min (range.start, c->start);
        range.end = std::max (range.end, c->end());
    }

    return range;
}

bool ClipActions::canPerform (Action a) const
{
    switch (a)
    {
        case Action::paste:         return ! clipboard.empty();
        case Action::selectAll:     return ! workspace.scene.clipList().empty();
        case Action::split:         return true;

        case Action::cut:
        case Action::copy:
        case Action::duplicate:
        case Action::remove:
        case Action::selectNone:
        case Action::muteSelection:
        case Action::nudgeLeft:
        case Action::nudgeRight:
        case Action::shorter:
        case Action::longer:        return ! workspace.selection.clips().empty();

        case Action::makeUnique:
        {
            const auto clips = selected();
            return ! clips.empty() && std::none_of (clips.begin(), clips.end(), [] (auto* c) { return c->audio.has_value(); });
        }

        default:                    return false;
    }
}

void ClipActions::perform (Action a)
{
    const auto step = juce::jmax<Ticks> (state.step (workspace.scene.bar()), notation::ticksPerBeat / 4);

    switch (a)
    {
        case Action::cut:           copy(); workspace.perform<commands::ClipDelete> ({ refs() }); break;
        case Action::copy:          copy(); break;
        case Action::paste:         paste(); break;
        case Action::duplicate:     duplicate(); break;
        case Action::remove:        workspace.perform<commands::ClipDelete> ({ refs() }); break;
        case Action::selectNone:    workspace.selection.clear(); break;
        case Action::muteSelection: toggleMute(); break;
        case Action::makeUnique:    workspace.perform<commands::ClipUnique> ({ refs() }); break;
        case Action::split:         splitAt (workspace.transport.position()); break;
        case Action::nudgeLeft:     nudge (-step); break;
        case Action::nudgeRight:    nudge (step); break;
        case Action::shorter:       resize (-step); break;
        case Action::longer:        resize (step); break;

        case Action::selectAll:
        {
            std::vector<int> all;
            for (auto& c : workspace.scene.clipList()) all.push_back (c.number);
            workspace.selection.setClips (std::move (all));
            break;
        }

        default: break;
    }
}

void ClipActions::copy()
{
    clipboard.clear();
    clipboardStart = extent()->start;

    for (auto* c : selected())
    {
        Copied copied { c->pattern, c->owner, c->start - clipboardStart, c->length, c->offset, c->mute, {}, {} };

        if (c->audio)
        {
            // In this order, because the later ones depend on the earlier: the length that is
            // possible depends on the speed and on where in the file the clip starts.
            for (const char* name : { "tempo", "warp", "follow", "loop", "loopTo", "loopFrom", "keepPitch", "speed", "pitch", "stretch", "reverse", "offset", "gain", "name", "len", "fadeIn", "fadeOut", "fadeInCurve", "fadeOutCurve" })
            {
                if (juce::String (name) == "speed" && copied.settings.contains ("follow = on")) continue;
                const Ref ref { Kind::clip, c->number };
                const auto property = commands::findProperty (workspace.session.project(), ref, name);
                if (! property) continue;
                const auto value = property->get (workspace.session.project(), ref);
                if (juce::String (name) == "warp" && value.empty()) continue;
                const bool isText = juce::String (name) == "name" || juce::String (name) == "warp";
                copied.settings << name << " = " << toJuce (isText ? quoteText (value) : value) << "\n";
            }

            copied.file = c->audio->file.getFullPathName();
        }

        clipboard.push_back (std::move (copied));
    }
}

/** Nothing if what the clip needs has been deleted since. */
juce::String ClipActions::scriptFor (const Copied& c, const juce::String& name, Ticks at) const
{
    const auto position = toJuce (notation::printPosition (workspace.session.project().toPosition (at + c.start)));
    juce::String script;

    if (c.file.isNotEmpty())
    {
        if (workspace.scene.track (c.track) == nullptr) return {};
        script << name << " = audio.add(t" << c.track << ", " << toJuce (quoteText (c.file.toStdString())) << ", at=" << position << ")\n";
        for (auto& line : juce::StringArray::fromLines (c.settings)) if (line.isNotEmpty()) script << name << "." << line << "\n";
    }
    else
    {
        if (workspace.scene.pattern (c.pattern) == nullptr) return {};
        script << name << " = clip.place(pat" << c.pattern << ", at=" << position << ", len=" << toJuce (notation::printTicks (c.length));
        if (c.offset > 0) script << ", offset=" << toJuce (notation::printTicks (c.offset));
        script << ")\n";
    }

    if (c.mute) script << name << ".mute = on\n";
    return script;
}

void ClipActions::paste()
{
    const auto at = workspace.scene.bars().snap (workspace.transport.position(), state.step (workspace.scene.bar()));
    juce::String script;
    int n = 0;
    for (auto& c : clipboard) script << scriptFor (c, "p" + juce::String (++n) + "x", at);

    if (script.isEmpty()) return workspace.report ({ "the tracks or patterns of the copied clips have been deleted" });

    if (const auto done = workspace.run ("Paste clips", script))
    {
        std::vector<int> pasted;
        for (auto& [name, ref] : done->bindings) pasted.push_back (ref.number);
        workspace.selection.setClips (std::move (pasted));
    }
}

void ClipActions::duplicate()
{
    std::set<int> before;
    for (auto& c : workspace.scene.clipList()) before.insert (c.number);

    // Clips that fill whole bars repeat after them, even when the last one ends early.
    const auto range = *extent();
    const auto end = std::max (workspace.scene.bars().snapUp (range.end, state.step (workspace.scene.bar())), range.start + snap::up (range.end - range.start, state.step (workspace.scene.bar())));
    if (! workspace.perform<commands::ClipCopy> ({ refs(), workspace.session.project().toPosition (end) })) return;

    std::vector<int> copies;
    for (auto& c : workspace.scene.clipList()) if (before.count (c.number) == 0) copies.push_back (c.number);
    workspace.selection.setClips (std::move (copies));
}

void ClipActions::nudge (Ticks by)
{
    const auto start = extent()->start;
    workspace.perform<commands::ClipMove> ({ refs(), workspace.session.project().toPosition (std::max<Ticks> (0, start + by)) });
}

void ClipActions::resize (Ticks by)
{
    juce::String script;
    for (auto* c : selected())
        if (c->length + by > 0)
            script << "c" << c->number << ".len = " << toJuce (notation::printTicks (c->length + by)) << "\n";
    if (script.isNotEmpty()) workspace.run ("Resize clips", script);
}

void ClipActions::toggleMute()
{
    const auto clips = selected();
    const bool mute = std::any_of (clips.begin(), clips.end(), [] (auto* c) { return ! c->mute; });
    juce::String script;
    for (auto* c : clips) script << "c" << c->number << ".mute = " << (mute ? "on" : "off") << "\n";
    workspace.run (mute ? "Mute clips" : "Unmute clips", script);
}

void ClipActions::splitAt (Ticks t)
{
    const auto position = toJuce (notation::printPosition (workspace.session.project().toPosition (t)));
    const auto& chosen = workspace.selection.clips();
    juce::String script;

    for (auto& c : workspace.scene.clipList())
        if (c.start < t && t < c.end() && (chosen.empty() || workspace.selection.hasClip (c.number)))
            script << "clip.split(c" << c.number << ", at=" << position << ")\n";

    if (script.isEmpty()) return workspace.report ({ "no clip crosses the playhead" });
    workspace.run ("Slice clips", script);
}
}
