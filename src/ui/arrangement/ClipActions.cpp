#include "ClipActions.h"
#include "commands/ClipCommands.h"
#include "commands/MashupCommands.h"
#include "commands/PatternCommands.h"
#include "commands/Properties.h"
#include "commands/RenderCommands.h"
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
    if (! canPerform (a)) return;           // chosen in a menu, and gone since
    const auto step = juce::jmax<Ticks> (state.step (workspace.scene.bar()), notation::ticksPerBeat / 4);

    switch (a)
    {
        case Action::cut:           copy(); workspace.perform<commands::ClipDelete> ({ refs() }, "Cut clips"); break;
        case Action::copy:          copy(); break;
        case Action::paste:         paste(); break;
        case Action::duplicate:     duplicate(); break;
        case Action::remove:        workspace.perform<commands::ClipDelete> ({ refs() }); break;
        case Action::selectNone:    workspace.selection.clear(); break;
        case Action::muteSelection: toggleMute(); break;
        case Action::makeUnique:    makeUnique(); break;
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
            // possible depends on the speed and on where in the file the clip starts. Markers turn following on.
            for (const char* name : { "tempo", "warp", "follow", "loop", "loopFrom", "loopTo", "keepPitch", "speed", "pitch", "stretch", "reverse", "offset",
                                     "gain", "name", "len", "fadeIn", "fadeOut", "fadeInCurve", "fadeOutCurve" })
            {
                if (juce::String (name) == "speed" && copied.settings.contains ("follow = on")) continue;
                const Ref ref { Kind::clip, c->number };
                const auto property = commands::findProperty (workspace.session.project(), ref, name);
                if (! property) continue;
                const auto value = property->get (workspace.session.project(), ref);
                copied.settings << name << " = " << toJuce (property->type == commands::PropertyInfo::Type::text ? quoteText (value) : value) << "\n";
            }

            copied.file = c->audio->file.getFullPathName();
        }

        clipboard.push_back (std::move (copied));
    }
}

/** Nothing if what the clip needs has been deleted since. */
juce::String ClipActions::scriptFor (const Copied& c, const juce::String& name, Ticks at) const
{
    const auto position = positionText (at + c.start);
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

/** What clips that were put somewhere by a script do to others there. */
juce::String ClipActions::settled (const juce::StringArray& names) const
{
    if (state.cutsBelow) return "clip.cutUnder([" + names.joinIntoString (", ") + "])\n";
    juce::String script;
    for (auto& name : names) script << "clip.trim(" << name << ", over=fade)\n";
    return script;
}

void ClipActions::paste()
{
    const auto at = workspace.scene.bars().snap (workspace.transport.position(), state.step (workspace.scene.bar()));
    juce::String script;
    int n = 0;
    juce::StringArray names;

    for (auto& c : clipboard)
    {
        const auto name = "pasted" + juce::String (++n);
        if (const auto part = scriptFor (c, name, at); part.isNotEmpty())
        {
            script << part;
            names.add (name);
        }
    }

    if (script.isEmpty()) return workspace.report ({ "the tracks or patterns of the copied clips have been deleted" });
    script << settled (names);
    if (const auto done = workspace.run ("Paste clips", script)) select (*done);
}

void ClipActions::duplicate()
{
    std::set<int> before;
    for (auto& c : workspace.scene.clipList()) before.insert (c.number);

    // Clips that fill whole bars repeat after them, even when the last one ends early.
    const auto range = *extent();
    const auto end = std::max (workspace.scene.bars().snapUp (range.end, state.step (workspace.scene.bar())), range.start + snap::up (range.end - range.start, state.step (workspace.scene.bar())));
    if (! workspace.perform<commands::ClipCopy> ({ refs(), workspace.session.project().toPosition (end), 1, state.over(), state.movesAutomation })) return;

    std::vector<int> copies;
    for (auto& c : workspace.scene.clipList()) if (before.count (c.number) == 0) copies.push_back (c.number);
    const auto length = range.end - range.start;
    workspace.selection.setClips (std::move (copies));
    if (onReveal) onReveal ({ end, end + length });
}

void ClipActions::nudge (Ticks by)
{
    const auto start = extent()->start;
    workspace.perform<commands::ClipMove> ({ refs(), workspace.session.project().toPosition (std::max<Ticks> (0, start + by)), {}, state.over(), state.movesAutomation });
}

void ClipActions::resize (Ticks by)
{
    juce::String script;
    juce::StringArray names;

    for (auto* c : selected())
        if (c->length + by > 0)
        {
            names.add ("c" + juce::String (c->number));
            script << names[names.size() - 1] << ".len = " << toJuce (notation::printTicks (c->length + by)) << "\n";
        }

    if (script.isEmpty()) return;
    script << settled (names);
    workspace.run ("Resize clips", script);
}

/** Clips of the same pattern go on sharing the new one. */
void ClipActions::makeUnique()
{
    std::map<int, juce::StringArray> byPattern;
    for (auto* c : selected()) byPattern[c->pattern].add ("c" + juce::String (c->number));
    juce::String script;
    for (auto& [pattern, clips] : byPattern) script << "clip.unique([" << clips.joinIntoString (", ") << "])\n";
    workspace.run ("Make clips unique", script);
}

/** The first of the new clips is shown, as there is one for each track. */
void ClipActions::bounce (bool withEffects)
{
    juce::StringArray clips;
    for (auto& ref : refs()) clips.add (toJuce (Ref (ref).toString()));
    workspace.render (clips.size() == 1 ? "Bounce clip" : "Bounce clips", "clip.bounce([" + clips.joinIntoString (", ") + "]" + (withEffects ? "" : ", effects=off") + ")");
}

bool ClipActions::canHandOver() const
{
    const auto clips = selected();
    return clips.size() == 2 && clips[0]->audio && clips[1]->audio && clips[0]->owner != clips[1]->owner;
}

void ClipActions::handOver()
{
    auto clips = selected();
    if (clips[1]->start < clips[0]->start) std::swap (clips[0], clips[1]);
    workspace.perform<commands::MashupHandOver> ({ { clips[0]->number }, { clips[1]->number }, {}, {}, {} }, "Hand over");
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
    std::vector<const ClipItem*> crossed;
    for (auto& c : workspace.scene.clipList())
        if (c.start < t && t < c.end() && (workspace.selection.clips().empty() || workspace.selection.hasClip (c.number))) crossed.push_back (&c);

    if (crossed.empty()) return workspace.report ({ "no clip crosses the playhead" });
    split (crossed, t);
}

/** From a menu, which may be open while an agent changes the song. */
void ClipActions::split (int clip, Ticks t)
{
    const auto* c = workspace.scene.clip (clip);
    if (c == nullptr || t <= c->start || t >= c->end()) return workspace.report ({ "the clip has changed since" });
    split (std::vector { c }, t);
}

/** The right-hand pieces are what is worked on next, so they get notes of their own and are selected. */
void ClipActions::split (const std::vector<const ClipItem*>& clips, Ticks t)
{
    const auto position = positionText (t);
    juce::String script;
    int n = 0;

    for (const auto* c : clips) script << "piece" << ++n << " = clip.split(c" << c->number << ", at=" << position << ", own=on)\n";

    if (const auto done = workspace.run ("Slice clips", script)) select (*done);
}

std::optional<TimeRange> ClipActions::barIn (int clip, Ticks at) const
{
    const auto* c = workspace.scene.clip (clip);
    if (c == nullptr || c->audio) return {};
    const auto& bars = workspace.scene.bars();
    const int bar = bars.barAt (std::clamp (at, c->start, c->end() - 1));
    return TimeRange { std::max (c->start, bars.startOf (bar)), std::min (c->end(), bars.startOf (bar + 1)) };
}

void ClipActions::makeBarDifferent (int clip, Ticks at)
{
    const auto bar = barIn (clip, at);
    if (! bar) return;
    const auto* c = workspace.scene.clip (clip);
    juce::String name = "c" + juce::String (clip), script;
    if (bar->start > c->start) { script << "middle = clip.split(" << name << ", at=" << positionText (bar->start) << ")\n"; name = "middle"; }
    if (bar->end < c->end())     script << "rest = clip.split(" << name << ", at=" << positionText (bar->end) << ")\n";

    // Only that bar is opened, unless its notes begin within a bar of the pattern and can't be cut out.
    const auto* pattern = workspace.scene.pattern (c->pattern);
    const bool isOnBar = (c->offset + bar->start - c->start) % workspace.scene.barIn (pattern->number) == 0;
    script << "clip.unique(" << name << (isOnBar ? ", crop=on" : "") << ")\n";

    const auto done = workspace.run ("Make a bar different", script);
    if (! done) return;
    const auto made = done->bindings.find ("middle");
    const auto* own = workspace.scene.clip (made != done->bindings.end() ? made->second.number : clip);
    openEditor (own->number, bar->start);
}

void ClipActions::openEditor (int clip, Ticks at) const
{
    const auto* c = workspace.scene.clip (clip);
    if (c == nullptr) return;
    const int track = workspace.selection.hasClip (clip) && workspace.selection.track() > 0 ? workspace.selection.track() : c->owner;
    Destination to { .view = workspace.viewFor (track), .track = track, .clip = clip };

    if (c->pattern != 0)
    {
        const auto shown = workspace.playedPosition (c->pattern).value_or (at - c->start + c->offset);
        to.range = { shown, shown };
    }

    workspace.open (to);
}

juce::String ClipActions::positionText (Ticks t) const      { return toJuce (notation::printPosition (workspace.session.project().toPosition (t))); }

/** The clips that a script named. The one that begins first is shown in the editors. */
void ClipActions::select (const commands::Session::Outcome& done)
{
    std::vector<int> made;
    const ClipItem* first = nullptr;

    for (auto& [name, ref] : done.bindings)
        if (const auto* c = ref.kind == Kind::clip ? workspace.scene.clip (ref.number) : nullptr)
        {
            made.push_back (c->number);
            if (first == nullptr || c->start < first->start) first = c;
        }

    if (first == nullptr) return;
    workspace.selection.selectClip (first->number, first->owner, first->pattern);
    workspace.selection.setClips (std::move (made));
}
}
