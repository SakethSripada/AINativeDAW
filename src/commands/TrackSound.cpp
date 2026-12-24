#include "TrackSound.h"
#include "commands/PresetCommands.h"
#include "devices/DevicePlugin.h"
#include "library/Catalog.h"
#include "library/SoundKinds.h"
#include "model/Clips.h"
#include "sampled/InstrumentDevice.h"
#include "sampled/KitKeys.h"

namespace daw::commands
{
namespace
{
using sampled::InstrumentDevice;

std::string text (const juce::ValueTree& tree, const juce::Identifier& id)      { return tree[id].toString().toStdString(); }

TrackSound toSound (const library::SoundEntry& e)       { return { e.id, e.name, e.kind, e.second }; }

/** A piano can have a recording for each key too, but over more octaves than a kit has drums for. */
bool looksLikeKit (const sampled::SfzSound& sound)
{
    constexpr int mostKeys = 60;
    return sound.highestKey - sound.lowestKey < mostKeys && ! sampled::kitKeys (sound).empty();
}

/** A file of one's own is called by its name, which mostly says what it is too. */
std::optional<TrackSound> ownFileIn (const devices::DevicePlugin& device)
{
    const auto fileAt = [] (const juce::String& path) { return juce::File::createFileWithoutCheckingPath (path); };
    const auto named = [] (const juce::File& file, const library::SoundPlace& place) { return TrackSound { {}, file.getFileNameWithoutExtension().toStdString(), place.kind, place.second }; };
    const std::string type (device.type()->id);

    if (const auto path = device.state[ids::sample].toString(); path.isNotEmpty())
    {
        // A slicer has a key for each slice, so its notes aren't those of one drum.
        const auto file = fileAt (path);
        return named (file, type == "sampler" ? library::placeOfSample (file) : library::placeOf ({ .device = type }));
    }

    const auto* instrument = dynamic_cast<const InstrumentDevice*> (device.processor());
    const auto path = instrument != nullptr ? device.dataText (InstrumentDevice::soundFile) : std::string();
    if (path.empty()) return {};
    const auto file = fileAt (juce::String::fromUTF8 (path.c_str()));
    const auto instrumentCalled = [&] (const char* category) { return library::placeOf ({ .name = file.getFileNameWithoutExtension().toStdString(), .device = type, .category = category }); };
    if (const auto place = instrumentCalled (""); place.kind != "synth") return named (file, place);
    if (const auto sound = instrument->sound(); sound != nullptr && looksLikeKit (*sound)) return named (file, instrumentCalled ("drum kit"));
    const auto place = library::placeOfSample (file);
    return named (file, place.kind.empty() ? instrumentCalled ("") : place);
}

/** The recording that was chosen, or the instrument itself. */
TrackSound recordingIn (const devices::DevicePlugin& device)
{
    auto& catalog = library::Catalog::get();

    if (dynamic_cast<const InstrumentDevice*> (device.processor()) != nullptr)
        if (const auto id = device.dataText (InstrumentDevice::soundName); ! id.empty())
        {
            const auto known = catalog.find (id);
            return known ? toSound (*known) : TrackSound { id, id.substr (id.find ('/') + 1), "synth", {} };
        }

    const std::string type (device.type()->id);
    const auto bare = catalog.find (type);
    return bare ? toSound (*bare) : TrackSound { type, type, "synth", {} };
}

/** What a project from before sounds were remembered says about its instrument. */
TrackSound recognize (const Project& p, te::Plugin& instrument)
{
    auto& catalog = library::Catalog::get();

    if (const auto* external = dynamic_cast<const te::ExternalPlugin*> (&instrument))
    {
        const auto id = external->desc.createIdentifierString().toStdString();
        const auto known = catalog.find (id);
        return known ? toSound (*known) : TrackSound { id, instrument.getName().toStdString(), "synth", {} };
    }

    const auto* device = dynamic_cast<const devices::DevicePlugin*> (&instrument);
    if (device == nullptr || device->type() == nullptr) return { {}, instrument.getName().toStdString(), "synth", {} };
    if (auto file = ownFileIn (*device)) return *file;

    if (const auto preset = text (instrument.state, ids::presetName); ! preset.empty())
    {
        // A preset belongs to its first device, which can be a note effect in front of the instrument.
        const auto* first = dynamic_cast<const devices::DevicePlugin*> (p.device (devicesOfPreset (p, { Project::numberOf (instrument.state) }).front().number));
        const auto id = std::string (first != nullptr && first->type() != nullptr ? first->type()->id : device->type()->id) + "/" + preset;
        if (const auto known = catalog.find (id)) return toSound (*known);
        auto place = library::placeOf ({ .name = preset, .device = std::string (device->type()->id) });
        return { id, preset, place.kind, place.second };
    }

    return recordingIn (*device);
}

te::Plugin* instrumentOn (const Project& p, const te::Track& track)
{
    for (auto* d : p.devicesOn ({ Kind::track, Project::numberOf (track.state) })) if (d->isSynth()) return d;
    return nullptr;
}

struct Clips { bool notes = false, audio = false, own = false; };       // own: not only the clips of the group around it

Clips clipsOn (const te::Track& track)
{
    Clips found;
    const auto* holder = dynamic_cast<const te::ClipTrack*> (&track);
    if (holder == nullptr) return found;

    for (auto* clip : holder->getClips())
        if (const auto* midi = dynamic_cast<const te::MidiClip*> (clip); midi != nullptr && patterns::isPlacement (*midi))
        {
            const auto pattern = track.edit.state.getChildWithName (ids::patterns).getChildWithProperty (ids::ref, clip->state[ids::patternRef]);
            found.notes = true;
            found.own = found.own || te::EditItemID::fromVar (pattern[ids::owner]) == track.itemID;
        }
        else found.audio = found.own = true;

    return found;
}

/** Nothing for a sample that neither its name nor any note says anything about yet. */
std::optional<TrackKind> kindByItself (const Project& p, const te::Track& track)
{
    if (const auto sound = soundOf (p, track))
    {
        if (sound->kind == "drums") return TrackKind::drums;
        if (! sound->kind.empty() && sound->id != "sampler") return TrackKind::melodic;

        // One that is only ever played as it is.
        const auto hits = hitsOf (p, track);
        return hits == Hits::none ? std::nullopt : std::optional (hits == Hits::onRoot ? TrackKind::drums : TrackKind::melodic);
    }

    for (auto* plugin : track.pluginList) if (dynamic_cast<const te::AuxReturnPlugin*> (plugin) != nullptr) return TrackKind::returns;
    const auto clips = clipsOn (track);
    return clips.audio ? TrackKind::audio : clips.notes ? TrackKind::melodic : TrackKind::empty;
}

bool isDrums (const Project& p, const te::Track& group)
{
    // Whatever the group hides when it is drawn as one row has to be in its own clips.
    bool hasDrum = false;
    for (auto* child : p.tracks())
    {
        if (child->getParentTrack() != &group) continue;
        if (Project::isGroup (*child) || clipsOn (*child).own) return false;
        const auto kind = kindByItself (p, *child);
        if (kind == TrackKind::drums) { hasDrum = true; continue; }

        // An 808 is written with the beat as often as not.
        const auto sound = soundOf (p, *child);
        const bool is808 = sound && sound->kind == "bass" && sound->second == "808";
        if (kind && ! is808) return false;
    }

    return hasDrum;
}
}

std::string_view nameOf (TrackKind kind)
{
    switch (kind)
    {
        case TrackKind::drums:      return "drums";
        case TrackKind::melodic:    return "melodic";
        case TrackKind::audio:      return "audio";
        case TrackKind::group:      return "group";
        case TrackKind::returns:    return "return";
        case TrackKind::empty:      break;
    }

    return "empty";
}

std::optional<TrackSound> soundOf (const Project& p, const te::Track& track)
{
    auto* instrument = instrumentOn (p, track);
    return instrument != nullptr ? std::optional (soundOf (p, *instrument)) : std::nullopt;
}

TrackSound soundOf (const Project& p, te::Plugin& instrument)
{
    const auto& state = instrument.state;
    if (! state.hasProperty (ids::soundId)) return recognize (p, instrument);

    const auto kind = state[ids::soundKind].toString();
    return { text (state, ids::soundId), text (state, ids::soundName), kind.upToFirstOccurrenceOf ("/", false, false).toStdString(), kind.fromFirstOccurrenceOf ("/", false, false).toStdString() };
}

Hits hitsOf (const Project& p, const te::Track& track)
{
    auto hits = Hits::none;
    const int number = Project::numberOf (track.state), root = Project::rootPitch (track);

    for (auto& pattern : patterns::all (p))
    {
        const auto notes = patterns::notesIn (p, pattern);
        const auto own = notes.find (number);
        if (own == notes.end() || own->second.empty()) continue;
        hits = Hits::onRoot;
        if (std::ranges::any_of (own->second, [&] (auto& n) { return n.pitch != root; })) return Hits::elsewhere;
    }

    return hits;
}

TrackKind kindOf (const Project& p, const te::Track& track)
{
    if (Project::isGroup (track)) return isDrums (p, track) ? TrackKind::drums : TrackKind::group;
    if (const auto kind = kindByItself (p, track)) return *kind;

    // Among drums it is the next one, which has no hits yet.
    const auto* group = track.getParentTrack();
    return group != nullptr && isDrums (p, *group) ? TrackKind::drums : TrackKind::melodic;
}

void rememberSound (Transaction& t, te::Plugin& instrument, const TrackSound& sound)
{
    auto& undo = t.project.undo();
    const auto set = [&] (const juce::Identifier& id, const std::string& value) { instrument.state.setProperty (id, juce::String::fromUTF8 (value.c_str()), &undo); };
    set (ids::soundId, sound.id);
    set (ids::soundName, sound.name);
    set (ids::soundKind, sound.kind + (sound.second.empty() ? "" : "/" + sound.second));
}

void rememberWhatPlays (Transaction& t, te::Plugin& instrument)
{
    if (const auto* device = dynamic_cast<const devices::DevicePlugin*> (&instrument); device != nullptr && device->type() != nullptr && instrument.isSynth())
        rememberSound (t, instrument, ownFileIn (*device).value_or (recordingIn (*device)));
}
}
