#include "TrackSound.h"
#include "commands/PresetCommands.h"
#include "devices/DevicePlugin.h"
#include "library/Catalog.h"
#include "library/SoundKinds.h"
#include "model/Clips.h"
#include "sampled/InstrumentDevice.h"

namespace daw::commands
{
namespace
{
using sampled::InstrumentDevice;

std::string text (const juce::ValueTree& tree, const juce::Identifier& id)      { return tree[id].toString().toStdString(); }

TrackSound toSound (const library::SoundEntry& e)       { return { e.id, e.name, e.kind, e.second }; }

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
    const std::string type (device->type()->id);

    if (const auto preset = text (instrument.state, ids::presetName); ! preset.empty())
    {
        // A preset belongs to its first device, which can be a note effect in front of the instrument.
        const auto* first = dynamic_cast<const devices::DevicePlugin*> (p.device (devicesOfPreset (p, { Project::numberOf (instrument.state) }).front().number));
        const auto id = std::string (first != nullptr && first->type() != nullptr ? first->type()->id : device->type()->id) + "/" + preset;
        if (const auto known = catalog.find (id)) return toSound (*known);
        auto place = library::placeOf ({ .name = preset, .device = type });
        return { id, preset, place.kind, place.second };
    }

    if (dynamic_cast<const InstrumentDevice*> (device->processor()) != nullptr)
    {
        if (const auto file = device->dataText (InstrumentDevice::soundFile); ! file.empty())
            return { {}, juce::File (juce::String::fromUTF8 (file.c_str())).getFileNameWithoutExtension().toStdString(), "synth", {} };

        if (const auto id = device->dataText (InstrumentDevice::soundName); ! id.empty())
        {
            const auto known = catalog.find (id);
            return known ? toSound (*known) : TrackSound { id, id.substr (id.find ('/') + 1), "synth", {} };
        }
    }

    const auto bare = catalog.find (type);
    return bare ? toSound (*bare) : TrackSound { type, type, "synth", {} };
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

enum class Keys { none, one, several };

/** Which keys the notes of a track use: only its root, at which a sample plays as it is, or others too. */
Keys keysOn (const Project& p, const te::Track& track)
{
    bool hasNotes = false;
    const int number = Project::numberOf (track.state), root = Project::rootPitch (track);

    for (auto& pattern : patterns::all (p))
    {
        const auto notes = patterns::notesIn (p, pattern);
        const auto own = notes.find (number);
        if (own == notes.end() || own->second.empty()) continue;
        hasNotes = true;
        if (std::ranges::any_of (own->second, [&] (auto& n) { return n.pitch != root; })) return Keys::several;
    }

    return hasNotes ? Keys::one : Keys::none;
}

bool isDrums (const Project& p, const te::Track& group)
{
    // Whatever the group hides when it is drawn as one row has to be in its own clips.
    bool hasDrum = false;
    for (auto* child : p.tracks())
    {
        if (child->getParentTrack() != &group) continue;
        if (Project::isGroup (*child) || clipsOn (*child).own) return false;
        if (kindOf (p, *child) == TrackKind::drums) { hasDrum = true; continue; }

        // An 808 is written with the beat as often as not, and a sample that has just been added has no hits yet that say what it is.
        const auto sound = soundOf (p, *child);
        const bool is808 = sound && sound->kind == "bass" && sound->second == "808";
        if (! sound || (! is808 && (sound->id != "sampler" || keysOn (p, *child) != Keys::none))) return false;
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

TrackKind kindOf (const Project& p, const te::Track& track)
{
    if (Project::isGroup (track)) return isDrums (p, track) ? TrackKind::drums : TrackKind::group;

    if (const auto sound = soundOf (p, track))
        return sound->kind == "drums" || (sound->id == "sampler" && keysOn (p, track) == Keys::one) ? TrackKind::drums : TrackKind::melodic;

    for (auto* plugin : track.pluginList) if (dynamic_cast<const te::AuxReturnPlugin*> (plugin) != nullptr) return TrackKind::returns;
    const auto clips = clipsOn (track);
    return clips.audio ? TrackKind::audio : clips.notes ? TrackKind::melodic : TrackKind::empty;
}

void rememberSound (Transaction& t, te::Plugin& instrument, const TrackSound& sound)
{
    auto& undo = t.project.undo();
    const auto set = [&] (const juce::Identifier& id, const std::string& value) { instrument.state.setProperty (id, juce::String::fromUTF8 (value.c_str()), &undo); };
    set (ids::soundId, sound.id);
    set (ids::soundName, sound.name);
    set (ids::soundKind, sound.kind + (sound.second.empty() ? "" : "/" + sound.second));
}
}
