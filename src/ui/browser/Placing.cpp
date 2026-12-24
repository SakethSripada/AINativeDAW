#include "Placing.h"
#include "base/Text.h"
#include "commands/PresetCommands.h"
#include "commands/TrackSound.h"
#include "devices/DevicePlugin.h"
#include "model/MidiFiles.h"
#include "notation/Time.h"

namespace daw::ui::placing
{
namespace
{
juce::String quoted (const juce::String& text)      { return toJuce (quoteText (text.toStdString())); }

/** Settings that make a sampler play the item. The rows of the step sequencer play a track's
    root, so that is the note at which the sample sounds as it is. */
juce::String samplerSettings (const juce::String& device, const BrowserItem& item, int root)
{
    juce::String script;
    script << device << ".sample = " << quoted (item.file.getFullPathName()) << "\n" << device << ".root = " << root << "\n";

    const bool isPart = ! item.part.isEmpty() && item.seconds > 0;
    script << device << ".start = " << (isPart ? item.part.getStart() / item.seconds * 100 : 0.0) << "\n"
           << device << ".end = " << (isPart ? item.part.getEnd() / item.seconds * 100 : 100.0) << "\n";
    return script;
}

/** Adds what the item is to a track, under a variable name that isn't used yet in the script. */
juce::String addTo (const juce::String& track, const BrowserItem& item, int root, const juce::String& variable)
{
    const auto type = item.kind == BrowserItem::Kind::sound ? juce::String ("sampler") : toJuce (item.device);
    juce::String script;
    script << variable << " = device.add(" << track << ", " << quoted (type);
    if (item.kind == BrowserItem::Kind::preset) script << ", preset=" << quoted (item.name);
    script << ")\n";
    if (item.kind == BrowserItem::Kind::sound) script << samplerSettings (variable, item, root);
    return script;
}

/** An instrument, a preset of one or a plugin as the catalog knows it. */
juce::String soundOf (const BrowserItem& item)
{
    return quoted (toJuce (item.device) + (item.kind == BrowserItem::Kind::preset ? "/" + item.name : juce::String()));
}

/** Below a track, or below the whole group that it is in. */
juce::String behind (const Workspace& w, int track)
{
    const auto* t = w.scene.track (track);
    while (t != nullptr && t->parent != 0) t = w.scene.track (t->parent);
    return t != nullptr ? ", after=" + toJuce (trackRef (t->number).toString()) : juce::String();
}

commands::TrackKind kindOf (const Workspace& w, int track)
{
    const auto* t = w.session.project().track (track);
    return t != nullptr ? commands::kindOf (w.session.project(), *t) : commands::TrackKind::empty;
}

/** The group that a single drum joins: the current one, or the only one there is. 0 if several could be meant. */
int drumGroup (const Workspace& w)
{
    const auto isDrums = [&] (const TrackItem* t) { return t != nullptr && t->isGroup && kindOf (w, t->number) == commands::TrackKind::drums; };
    const auto* t = w.scene.track (w.selection.track());
    if (isDrums (t)) return t->number;
    if (t != nullptr && isDrums (w.scene.track (t->parent))) return t->parent;

    std::vector<int> found;
    for (auto& each : w.scene.trackList()) if (isDrums (&each)) found.push_back (each.number);
    return found.size() == 1 ? found.front() : 0;
}

bool makesSound (const BrowserItem& item)           { return item.kind == BrowserItem::Kind::sound || item.isInstrument; }

/** The track plays a sample from now on, in place of its instrument. If it has several, that is the
    first; the others were added to play along. */
juce::String samplerOn (const Workspace& w, int track, const juce::String& name, const BrowserItem& item, int root)
{
    juce::String script;
    int numInstruments = 0;

    for (auto* plugin : w.session.project().devicesOn (trackRef (track)))
    {
        if (! plugin->isSynth() || ++numInstruments > 1) continue;
        const auto device = toJuce (Ref { Kind::device, Project::numberOf (plugin->state) }.toString());
        const auto* builtIn = dynamic_cast<const devices::DevicePlugin*> (plugin);

        // A sampler stays, with what was automated and set around it.
        if (builtIn != nullptr && builtIn->type() != nullptr && builtIn->type()->id == "sampler")
            return samplerSettings (device, item, root);

        script << "device.delete(" << device << ")\n";
    }

    script << addTo (name, item, root, "added");
    if (numInstruments > 1) script << "device.move(added, on=" << name << ")\n";       // to where the first one was
    return script;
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

    if (! makesSound (item)) return items.size() == 1 ? std::optional (addTo (name, item, t->root, "added")) : std::nullopt;
    if (t->isGroup) return onNewTracks (w, items, track);

    const auto script = item.isInstrument ? "sound.use(" + soundOf (item) + ", on=" + name + ")\n" : samplerOn (w, track, name, item, t->root);

    if (items.size() == 1) return script;

    const auto others = onNewTracks (w, { items.begin() + 1, items.end() }, t->parent);
    return others ? std::optional (script + *others) : std::nullopt;
}

std::optional<juce::String> intoDevice (const Workspace& w, int device, const BrowserItems& items)
{
    const auto* d = w.scene.device (device);
    if (d == nullptr || items.size() != 1) return {};
    const auto& item = items.front();
    const auto name = toJuce (Ref { Kind::device, device }.toString());

    if (item.kind == BrowserItem::Kind::preset)
    {
        if (item.device != d->type) return {};

        // With note effects in front, the sound of a track is more than this device.
        auto& project = w.session.project();
        const bool isAlone = project.device (device)->isSynth() && commands::devicesOfPreset (project, { device }).front().number == device;
        if (item.isInstrument && ! isAlone) return {};
        if (item.isInstrument) return "sound.use(" + soundOf (item) + ", on=" + toJuce (trackRef (w.scene.channelOf (device)).toString()) + ", instead=" + name + ")\n";
        return "preset.load(" + name + ", " + quoted (item.name) + ")\n";
    }

    if (item.kind != BrowserItem::Kind::sound) return {};
    if (d->type == "convolution" || d->type == "amp") return name + ".file = " + quoted (item.file.getFullPathName()) + "\n";
    if (d->type == "slicer") return name + ".sample = " + quoted (item.file.getFullPathName()) + "\n";
    const auto* t = w.scene.track (w.scene.channelOf (device));
    return d->type == "sampler" && t != nullptr ? std::optional (samplerSettings (name, item, t->root)) : std::nullopt;
}

std::optional<juce::String> inChain (const Workspace& w, int channel, int after, const BrowserItems& items)
{
    if (items.size() != 1 || makesSound (items.front()) || items.front().kind == BrowserItem::Kind::midi) return onTrack (w, channel, items);
    const auto name = toJuce (channelRef (channel).toString());
    const auto script = addTo (name, items.front(), 0, "added");
    return script + (after != 0 ? "device.move(added, after=" + toJuce (Ref { Kind::device, after }.toString()) + ")\n" : "device.move(added, on=" + name + ")\n");
}

std::optional<juce::String> onNewTracks (const Workspace& w, const BrowserItems& items, int group, int below)
{
    if (items.empty() || ! std::all_of (items.begin(), items.end(), makesSound)) return {};
    juce::String script;
    int n = 0;

    for (auto& item : items)
    {
        const auto track = "track" + juce::String (++n);
        script << track << (item.isInstrument ? " = sound.add(" + soundOf (item) : " = track.add(" + quoted (item.name));
        if (group != 0 && w.scene.track (group) != nullptr) script << ", in=" << toJuce (trackRef (group).toString());
        else script << behind (w, below);
        script << ")\n";
        if (! item.isInstrument) script << addTo (track, item, 60, "device" + juce::String (n));
    }

    return script;
}

std::optional<juce::String> asClips (const Workspace& w, int track, Ticks at, const BrowserItems& items, int below)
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
            script << name << " = track.add(" << quoted (item.name) << behind (w, below) << ")\n";
        }

        script << addClip (w, name, at, item, "clip" + juce::String (n));
    }

    return script;
}

std::optional<juce::String> anywhere (const Workspace& w, const BrowserItem& item)
{
    using Kind = commands::TrackKind;
    const int track = w.selection.track();
    const bool isSound = item.kind == BrowserItem::Kind::sound;

    if (item.kind == BrowserItem::Kind::midi || (isSound && item.facts.isLoop))
        return asClips (w, 0, w.scene.bars().snapDown (w.transport.position(), w.scene.bar()), { item }, track);
    if (! makesSound (item)) return onTrack (w, track, { item });
    if (w.scene.track (track) != nullptr && kindOf (w, track) == Kind::empty) return onTrack (w, track, { item });
    return onNewTracks (w, { item }, isSound ? drumGroup (w) : 0, track);
}

bool run (Workspace& w, const juce::String& label, const juce::String& script)
{
    const auto done = w.run (label, script);
    if (! done) return false;
    w.openAdded (done->changes);
    return true;
}

Ticks clipLength (const Workspace& w, const BrowserItem& item, Ticks at)
{
    const double seconds = item.part.isEmpty() ? item.seconds : item.part.getLength();
    return std::max<Ticks> (seconds > 0 ? 1 : 0, notation::fromBeats (seconds / fileSecondsPerBeat (w, item, at)));
}
}
