#include "Placing.h"
#include "base/Text.h"
#include "commands/PresetCommands.h"
#include "commands/TrackSound.h"
#include "model/MidiFiles.h"
#include "notation/Time.h"

namespace daw::ui::placing
{
namespace
{
juce::String quoted (const juce::String& text)      { return toJuce (quoteText (text.toStdString())); }

/** What makes a sound, as sound.add and sound.use take it: a sample by its path, the rest as the catalog knows it. */
juce::String soundOf (const BrowserItem& item)
{
    if (item.kind == BrowserItem::Kind::sound) return quoted (item.file.getFullPathName());
    return quoted (toJuce (item.device) + (item.kind == BrowserItem::Kind::preset ? "/" + item.name : juce::String()));
}

bool makesSound (const BrowserItem& item)           { return item.kind == BrowserItem::Kind::sound || item.isInstrument; }

/** Only the part of a sample that was chosen, which is all that a sampler has to be told besides. */
bool hasPart (const BrowserItem& item)              { return item.kind == BrowserItem::Kind::sound && ! item.part.isEmpty() && item.seconds > 0; }

/** The track plays the item from now on, in place of its first instrument or of the one that is given. */
juce::String useOn (const juce::String& track, const BrowserItem& item, const juce::String& variable, const juce::String& instead = {})
{
    juce::String script;
    if (hasPart (item)) script << variable << " = ";
    script << "sound.use(" << soundOf (item) << ", on=" << track;
    if (instead.isNotEmpty()) script << ", instead=" << instead;
    script << ")\n";
    if (hasPart (item))
        script << variable << ".start = " << item.part.getStart() / item.seconds * 100 << "\n" << variable << ".end = " << item.part.getEnd() / item.seconds * 100 << "\n";
    return script;
}

/** Adds an effect to a track. */
juce::String addTo (const juce::String& track, const BrowserItem& item)
{
    juce::String script;
    script << "added = device.add(" << track << ", " << quoted (toJuce (item.device));
    if (item.kind == BrowserItem::Kind::preset) script << ", preset=" << quoted (item.name);
    return script << ")\n";
}

/** False for a group, for recordings and for what others send to, which can't play an instrument. */
bool playsNotes (const Workspace& w, int track)
{
    const auto* t = w.session.project().track (track);
    if (t == nullptr || Project::isGroup (*t)) return false;
    const auto kind = commands::kindOf (w.session.project(), *t);
    return kind != commands::TrackKind::audio && kind != commands::TrackKind::returns;
}

double fileSecondsPerBeat (const Workspace& w, const BrowserItem& item, Ticks at)
{
    return 60.0 / (item.facts.tempo ? *item.facts.tempo : w.scene.tempoAt (at));
}

/** One clip under a variable name. */
juce::String addClip (const Workspace& w, const juce::String& track, Ticks at, const BrowserItem& item, const juce::String& variable)
{
    juce::String script;
    script << variable << " = audio.add(" << track << ", " << quoted (item.file.getFullPathName()) << ", at=" << toJuce (notation::printPosition (w.scene.bars().toPosition (at)));
    if (! item.part.isEmpty()) script << ", len=" << toJuce (notation::printTicks (clipLength (w, item, at)));

    // A part that was chosen by hand starts where it was cut, not on a bar.
    if (item.isSynced && item.part.isEmpty()) script << ", fit=on";
    else if (item.facts.tempo) script << ", tempo=" << *item.facts.tempo;
    script << ")\n";
    if (! item.part.isEmpty()) script << variable << ".offset = " << item.part.getStart() << "\n";
    return script;
}
}

juce::String describeUse (const Workspace& w, int track, const BrowserItem& item)
{
    const auto* t = w.scene.track (track);
    const auto name = t != nullptr ? t->name : juce::String ("Master");
    if (! makesSound (item) || t == nullptr || t->isGroup) return "Add " + item.name + " to " + name;
    return playsNotes (w, track) ? "Play " + name + " with " + item.name : "Add " + item.name + " on a new track";
}

bool canPlace (const juce::String& path)
{
    const juce::File file (path);
    return file.hasFileExtension ("wav;wave;aif;aiff;flac;ogg;mp3") || midifiles::isMidiFile (file);
}

BrowserItems itemsFrom (const juce::StringArray& paths)
{
    BrowserItems items;

    for (auto& path : paths)
        if (canPlace (path))
        {
            BrowserItem item;
            item.file = juce::File (path);
            item.name = item.file.getFileNameWithoutExtension();
            if (midifiles::isMidiFile (item.file)) item.kind = BrowserItem::Kind::midi;
            else item.facts = library::factsFrom (item.file.getParentDirectory().getFileName() + "/" + item.name);
            items.push_back (std::move (item));
        }

    return items;
}

std::optional<juce::String> onTrack (const Workspace& w, int track, const BrowserItems& items)
{
    const auto* t = w.scene.track (track);
    if (t == nullptr || items.empty()) return {};
    const auto& item = items.front();
    if (item.kind == BrowserItem::Kind::midi) return {};
    const auto name = toJuce (trackRef (track).toString());

    if (! makesSound (item)) return items.size() == 1 ? std::optional (addTo (name, item)) : std::nullopt;
    if (! playsNotes (w, track)) return onNewTracks (w, items, t->isGroup ? track : t->parent);

    const auto script = useOn (name, item, "added");
    if (items.size() == 1) return script;

    const auto others = onNewTracks (w, { items.begin() + 1, items.end() }, t->parent);
    return others ? std::optional (script + *others) : std::nullopt;
}

std::optional<juce::String> intoDevice (const Workspace& w, int device, const BrowserItems& items)
{
    const auto* d = w.scene.device (device);
    if (d == nullptr || items.size() != 1) return {};
    const auto& item = items.front();
    const auto name = toJuce (Ref { Kind::device, device }.toString()), track = toJuce (trackRef (w.scene.channelOf (device)).toString());

    if (item.kind == BrowserItem::Kind::preset)
    {
        if (item.device != d->type) return {};

        // With note effects in front, the sound of a track is more than this device.
        auto& project = w.session.project();
        const bool isAlone = project.device (device)->isSynth() && commands::devicesOfPreset (project, { device }).front().number == device;
        if (item.isInstrument && ! isAlone) return {};
        if (item.isInstrument) return useOn (track, item, "added", name);
        return "preset.load(" + name + ", " + quoted (item.name) + ")\n";
    }

    if (item.kind != BrowserItem::Kind::sound) return {};
    if (d->type == "slicer") return name + ".sample = " + quoted (item.file.getFullPathName()) + "\n";
    return d->type == "sampler" && playsNotes (w, w.scene.channelOf (device)) ? std::optional (useOn (track, item, "added", name)) : std::nullopt;
}

std::optional<juce::String> inChain (const Workspace& w, int channel, int after, const BrowserItems& items)
{
    if (items.size() != 1 || makesSound (items.front()) || items.front().kind == BrowserItem::Kind::midi) return onTrack (w, channel, items);
    const auto name = toJuce (channelRef (channel).toString());
    const auto script = addTo (name, items.front());
    return script + (after != 0 ? "device.move(added, after=" + toJuce (Ref { Kind::device, after }.toString()) + ")\n" : "device.move(added, on=" + name + ")\n");
}

std::optional<juce::String> onNewTracks (const Workspace& w, const BrowserItems& items, int group)
{
    if (items.empty() || ! std::all_of (items.begin(), items.end(), makesSound)) return {};
    juce::String script;
    int n = 0;

    for (auto& item : items)
    {
        const auto track = "track" + juce::String (++n);
        script << track << " = sound.add(" << soundOf (item);
        if (group != 0 && w.scene.track (group) != nullptr) script << ", in=" << toJuce (trackRef (group).toString());
        script << ")\n";
        if (hasPart (item)) script << useOn (track, item, "device" + juce::String (n));       // for the instrument, which has the part
    }

    return script;
}

std::optional<juce::String> asClips (const Workspace& w, int track, Ticks at, const BrowserItems& items)
{
    if (items.empty() || ! std::all_of (items.begin(), items.end(), [] (auto& i) { return i.kind == BrowserItem::Kind::sound || i.kind == BrowserItem::Kind::midi; })) return {};
    if (const auto* t = w.scene.track (track); track != 0 && (t == nullptr || t->isGroup)) return {};

    juce::String script;
    int n = 0;

    for (auto& item : items)
    {
        auto name = toJuce (trackRef (track).toString());

        if (item.kind == BrowserItem::Kind::midi)
        {
            // Its parts need a track each, unless it is dropped on one.
            script << "midi.import(" << quoted (item.file.getFullPathName()) << ", at=" << toJuce (notation::printPosition (w.scene.bars().toPosition (at)));
            if (++n == 1 && track != 0) script << ", track=" << name;
            script << ")\n";
            continue;
        }

        if (++n > 1 || track == 0)
        {
            name = "track" + juce::String (n);
            script << name << " = track.add(" << quoted (item.name) << ")\n";
        }

        script << addClip (w, name, at, item, "clip" + juce::String (n));
    }

    return script;
}

bool run (Workspace& w, const juce::String& label, const juce::String& script)
{
    const auto done = w.run (label, script);
    if (! done) return false;
    if (const auto made = done->bindings.find ("track1"); made != done->bindings.end()) w.selectTrack (made->second.number);
    return true;
}

Ticks clipLength (const Workspace& w, const BrowserItem& item, Ticks at)
{
    const double seconds = item.part.isEmpty() ? item.seconds : item.part.getLength();
    return std::max<Ticks> (seconds > 0 ? 1 : 0, notation::fromBeats (seconds / fileSecondsPerBeat (w, item, at)));
}
}
