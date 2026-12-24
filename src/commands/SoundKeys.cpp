#include "SoundKeys.h"
#include "devices/DevicePlugin.h"
#include "model/Patterns.h"
#include "notation/Pitch.h"
#include "sampled/InstrumentDevice.h"

namespace daw::commands
{
namespace
{
using library::Catalog;
using library::SoundEntry;
using Keys = std::bitset<128>;

constexpr int usualRoot = 60;

/** The notes that a device has a sound for. Only recordings can lack some. */
Keys keysOf (te::Plugin& plugin)
{
    const auto* device = dynamic_cast<const devices::DevicePlugin*> (&plugin);
    const auto* instrument = device != nullptr ? dynamic_cast<const sampled::InstrumentDevice*> (device->processor()) : nullptr;
    const auto sound = instrument != nullptr ? instrument->sound() : nullptr;
    if (sound == nullptr) return Keys().set();

    const int transpose = juce::roundToInt (device->getAutomatableParameterByID ("transpose")->getCurrentExplicitValue());
    return transpose >= 0 ? sound->keys >> (std::size_t) transpose : sound->keys << (std::size_t) -transpose;
}

bool isKit (const std::optional<TrackSound>& sound)     { return sound && sound->kind == "drums" && sound->second == "kit"; }

/** The key of a kit's drum that is called the same, or at least a hat for a hat. */
std::optional<int> keyNamed (const std::map<int, std::string>& names, std::string drum)
{
    if (drum == "cymbal") drum = "crash";
    if (drum.empty()) return {};
    for (auto& [key, name] : names) if (name == drum) return key;
    for (auto& [key, name] : names) if (name.find (drum) != std::string::npos) return key;
    return {};
}

int keyFor (const std::optional<TrackSound>& before, int root, const SoundEntry& now, const Keys& keys)
{
    const auto has = [&] (int key) { return keys[(std::size_t) key]; };
    const bool wasKit = isKit (before), wasDrum = before && before->kind == "drums";

    // Any note can play a melody, and a sample is tuned to the root.
    if (now.kind != "drums" || now.id.empty()) return root;

    if (now.type == SoundEntry::Type::kit)
    {
        if (wasKit && has (root)) return root;
        auto names = wasKit ? Catalog::get().keyNames (before->id) : std::map<int, std::string>();
        if (const auto same = keyNamed (Catalog::get().keyNames (now.id), wasKit ? names[root] : before ? before->second : std::string()); same && has (*same)) return *same;
        if (wasDrum && has (root)) return root;
    }
    else if (wasDrum && ! wasKit && has (root))
    {
        // Somebody has tuned it, and that stays.
        if (const auto known = Catalog::get().find (before->id); known && root != known->root.value_or (usualRoot)) return root;
    }

    if (const int own = now.root.value_or (usualRoot); has (own)) return own;
    for (int key = 0; key < 128; ++key) if (has (key)) return key;
    return root;
}

/** Every pattern in which the track has notes, with those. */
std::vector<std::pair<juce::ValueTree, std::vector<notation::Note>>> notesOf (const Project& p, const te::Track& track)
{
    std::vector<std::pair<juce::ValueTree, std::vector<notation::Note>>> found;
    for (auto& pattern : patterns::all (p))
        if (auto notes = patterns::notesIn (p, pattern)[Project::numberOf (track.state)]; ! notes.empty()) found.emplace_back (pattern, std::move (notes));
    return found;
}
}

void setRoot (Transaction& t, te::Track& track, std::optional<int> pitch)
{
    const auto before = Project::rootPitch (track);
    if (pitch) track.state.setProperty (ids::rootPitch, *pitch, &t.project.undo());
    else       track.state.removeProperty (ids::rootPitch, &t.project.undo());

    if (const auto now = Project::rootPitch (track); now != before)
        t.changed ({ Kind::track, Project::numberOf (track.state) }, "root", notation::printPitch (before), notation::printPitch (now));
}

void moveHits (Transaction& t, te::Track& track, const std::optional<TrackSound>& before, const SoundEntry& now, te::Plugin& device)
{
    if (hitsOf (t.project, track) != Hits::onRoot) return;
    const Ref ref { Kind::track, Project::numberOf (track.state) };
    const int root = Project::rootPitch (track), key = keyFor (before, root, now, keysOf (device));
    if (key == root) return;

    for (auto& [pattern, notes] : notesOf (t.project, track))
    {
        for (auto& n : notes) n.pitch = key;
        patterns::setNotes (t.project, pattern, ref.number, notes);
        t.changed ({ Kind::pattern, Project::numberOf (pattern) }, "notes");
    }

    setRoot (t, track, key);
    const auto names = Catalog::get().keyNames (now.id);
    const auto name = names.find (key);
    const auto pitch = notation::printPitch (key);
    t.notice (ref.toString() + "'s hits are on " + pitch + " now, " + (name != names.end() && name->second != pitch ? "the " + name->second + " of '" : "the key of '") + now.name + "'");
}

void noticeUnheard (Transaction& t, const te::Track& track, const SoundEntry& now, te::Plugin& device)
{
    const auto keys = keysOf (device);
    if (keys.all() || keys.none()) return;
    std::size_t all = 0, unheard = 0;

    for (auto& [pattern, notes] : notesOf (t.project, track))
    {
        all += notes.size();
        unheard += (std::size_t) std::ranges::count_if (notes, [&] (auto& n) { return ! keys[(std::size_t) n.pitch]; });
    }

    if (unheard == 0) return;
    int low = 0, high = 127;
    while (! keys[(std::size_t) low]) ++low;
    while (! keys[(std::size_t) high]) --high;
    t.notice (std::to_string (unheard) + " of " + std::to_string (all) + (all == 1 ? " note on " : " notes on ") + Ref { Kind::track, Project::numberOf (track.state) }.toString() + " won't be heard, because '"
                + now.name + "' has no sound for " + (unheard == 1 ? "it" : "them") + "; it plays " + notation::printPitch (low) + " to " + notation::printPitch (high));
}
}
