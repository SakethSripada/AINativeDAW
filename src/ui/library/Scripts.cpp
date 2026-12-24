#include "Scripts.h"
#include "base/Text.h"
#include "commands/PresetCommands.h"
#include "devices/DevicePlugin.h"
#include "library/PresetText.h"
#include "notation/Time.h"
#include "ui/library/Placing.h"

namespace daw::ui::scripts
{
namespace
{
using Kind = LibraryItem::Kind;

constexpr int usualRoot = 60;

juce::String positionText (const Workspace& w, Ticks at)    { return toJuce (notation::printPosition (w.scene.bars().toPosition (at))); }
juce::String spotText (Spot spot)
{
    return (spot.in != 0 ? ", in=" + nameOf (spot.in) : juce::String()) + (spot.after != 0 ? ", after=" + nameOf (spot.after) : juce::String());
}

/** Settings that make a sampler play the item. The rows of Steps play a track's root, so that is the note at which
    the sample sounds as it is. */
juce::String samplerSettings (const juce::String& device, const LibraryItem& item, int root)
{
    const bool isPart = ! item.part.isEmpty() && item.seconds > 0;
    juce::String script;
    script << device << ".sample = " << quoted (item.file.getFullPathName()) << "\n" << device << ".root = " << root << "\n"
           << device << ".start = " << (isPart ? item.part.getStart() / item.seconds * 100 : 0.0) << "\n"
           << device << ".end = " << (isPart ? item.part.getEnd() / item.seconds * 100 : 100.0) << "\n";
    return script;
}

juce::String addSampler (const juce::String& track, const LibraryItem& item, int root, const juce::String& variable)
{
    return variable + " = device.add(" + track + ", 'sampler')\n" + samplerSettings (variable, item, root);
}
}

juce::String quoted (const juce::String& text)      { return toJuce (quoteText (text.toStdString())); }
juce::String nameOf (int track)                     { return toJuce (channelRef (track).toString()); }

juce::String newTrack (const LibraryItem& item, Spot spot, int number)
{
    const auto track = "track" + juce::String (number);
    if (item.kind == Kind::catalog) return track + " = sound.add(" + quoted (toJuce (item.entry.id)) + spotText (spot) + ")\n";
    return track + " = track.add(" + quoted (item.name) + spotText (spot) + ")\n" + addSampler (track, item, usualRoot, "sampler" + juce::String (number));
}

juce::String newDrum (const LibraryItem& item, int drums)
{
    if (item.kind == Kind::catalog) return "track1 = drum.add(" + nameOf (drums) + ", " + quoted (toJuce (item.entry.id)) + ")\n";
    return "track1 = drum.add(" + nameOf (drums) + ", name=" + quoted (item.name) + ")\n" + addSampler ("track1", item, usualRoot, "sampler1");
}

juce::String use (const Workspace& w, const LibraryItem& item, int track)
{
    const auto name = nameOf (track);
    if (item.kind == Kind::catalog) return "device1 = sound.use(" + quoted (toJuce (item.entry.id)) + ", on=" + name + ")\n";

    const auto* t = w.scene.track (track);
    const int root = t != nullptr ? t->root : usualRoot;
    juce::String script;
    int numInstruments = 0;

    // If there are several instruments, the first one is the sound; the others were added to play along.
    for (auto* plugin : w.session.project().devicesOn (trackRef (track)))
    {
        if (! plugin->isSynth() || ++numInstruments > 1) continue;
        const auto device = toJuce (deviceRef (Project::numberOf (plugin->state)).toString());
        const auto* builtIn = dynamic_cast<const devices::DevicePlugin*> (plugin);

        // A sampler stays, with what was automated and set around it.
        if (builtIn != nullptr && builtIn->type() != nullptr && builtIn->type()->id == "sampler") return samplerSettings (device, item, root);
        script << "device.delete(" << device << ")\n";
    }

    script << addSampler (name, item, root, "device1");
    if (numInstruments > 1) script << "device.move(device1, on=" << name << ")\n";      // to where the first one was
    return script;
}

std::optional<juce::String> intoDevice (const Workspace& w, const LibraryItem& item, int device)
{
    const auto* d = w.scene.device (device);
    if (d == nullptr || item.kind == Kind::midi) return {};
    const auto name = toJuce (deviceRef (device).toString());
    const int channel = w.scene.channelOf (device);

    if (item.kind == Kind::audio)
    {
        if (d->type == "convolution" || d->type == "amp") return name + ".file = " + quoted (item.file.getFullPathName()) + "\n";
        if (d->type == "slicer") return name + ".sample = " + quoted (item.file.getFullPathName()) + "\n";
        const auto* t = w.scene.track (channel);
        return d->type == "sampler" && t != nullptr ? std::optional (samplerSettings (name, item, t->root)) : std::nullopt;
    }

    if (item.role() != LibraryItem::Role::effect) return d->isInstrument && channel > 0 ? std::optional ("device1 = sound.use(" + quoted (toJuce (item.entry.id)) + ", on=" + nameOf (channel) + ", instead=" + name + ")\n") : std::nullopt;
    const auto preset = library::Catalog::get().presetOf (item.entry.id);
    return preset && preset->device == d->type && preset->device != item.entry.id ? std::optional ("preset.load(" + name + ", " + quoted (item.name) + ")\n") : std::nullopt;
}

juce::String addEffect (const LibraryItem& item, int channel, std::optional<int> after)
{
    const auto track = nameOf (channel);
    const auto preset = library::Catalog::get().presetOf (item.entry.id);
    const auto type = preset ? preset->device : item.entry.id;
    juce::String script = "device1 = device.add(" + track + ", " + quoted (toJuce (type)) + (type != item.entry.id ? ", preset=" + quoted (item.name) : juce::String()) + ")\n";
    if (after) script << (*after != 0 ? "device.move(device1, after=" + toJuce (deviceRef (*after).toString()) + ")\n" : "device.move(device1, on=" + track + ")\n");
    return script;
}

juce::String clip (const Workspace& w, const LibraryItem& item, int track, Ticks at, Spot spot, int number)
{
    juce::String script, name = nameOf (track);
    const auto variable = "clip" + juce::String (number);

    if (track == 0)
    {
        name = "track" + juce::String (number);
        script << name << " = track.add(" << quoted (item.name) << spotText (spot) << ")\n";
    }

    script << variable << " = audio.add(" << name << ", " << quoted (item.file.getFullPathName()) << ", at=" << positionText (w, at);
    if (! item.part.isEmpty()) script << ", len=" << toJuce (notation::printTicks (placing::clipLength (w, item, at)));

    // A part that was chosen by hand starts where it was cut, not on a bar.
    if (item.isSynced && item.part.isEmpty()) script << ", fit=on";
    else if (item.facts.tempo) script << ", tempo=" << *item.facts.tempo;
    script << ")\n";
    if (! item.part.isEmpty()) script << variable << ".offset = " << item.part.getStart() << "\n";
    return script;
}

juce::String notes (const Workspace& w, const LibraryItem& item, int track, Ticks at)
{
    return "midi.import(" + quoted (item.file.getFullPathName()) + ", at=" + positionText (w, at) + (track != 0 ? ", track=" + nameOf (track) : juce::String()) + ")\n";
}
}
