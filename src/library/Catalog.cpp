#include "Catalog.h"
#include "base/OldNames.h"
#include "devices/Catalog.h"
#include "dsp/devices/kit/KitParameters.h"
#include "library/PresetFacts.h"
#include "library/Presets.h"
#include "library/PresetWords.h"
#include "library/SoundKinds.h"
#include "notation/Pitch.h"
#include "sampled/KitKeys.h"

namespace daw::library
{
namespace
{
using presets::Preset;
using Type = SoundEntry::Type;

constexpr int bassRoot = 36, kitRoot = 36;

juce::String toJuce (std::string_view text)             { return juce::String::fromUTF8 (text.data(), (int) text.size()); }
bool isSame (std::string_view a, std::string_view b)    { return toJuce (a).equalsIgnoreCase (toJuce (b)); }

std::string idOf (const Preset& p)      { return p.device + "/" + p.name; }

SoundEntry entryFor (const Preset& p, std::string id)
{
    auto place = placeOf (p);
    SoundEntry e;
    e.id = std::move (id);
    e.name = p.name;
    e.type = place.kind == effectKind ? Type::effect : place.second == "kit" ? Type::kit : place.kind == "drums" ? Type::drum : Type::instrument;
    e.root = e.type == Type::kit ? kitRoot : place.kind == "bass" ? bassRoot : std::optional<int>();
    if (const auto note = notation::parsePitch (p.note); note && e.type != Type::effect) e.root = *note;
    e.kind = std::move (place.kind);
    e.second = std::move (place.second);
    e.track = std::move (place.track);
    e.words = p.characters;
    e.words.insert (e.words.end(), p.genres.begin(), p.genres.end());
    e.whyNot = presets::missingSound (p);
    e.canHear = e.whyNot.empty();
    return e;
}

/** Basses before leads, and among them the subs before the wobbles, as the words of the presets have them. */
int orderOf (const Preset& p)
{
    const auto& all = presets::categories();
    const auto category = std::ranges::find (all, presets::categoryOf (p), &presets::Category::name);
    if (category == all.end()) return 1000 * (int) all.size();
    const auto kind = std::ranges::find (category->kinds, presets::kindOf (p));
    return 1000 * (int) (category - all.begin()) + (int) (kind - category->kinds.begin());
}

int placeOfKind (std::string_view kind)
{
    return (int) (std::ranges::find (soundKinds(), kind, &SoundKind::id) - soundKinds().begin());
}

bool isWanted (const SoundEntry& e, std::string_view kind)      { return kind.empty() ? e.kind != effectKind : e.kind == kind; }

}

Catalog& Catalog::get()
{
    static Catalog catalog;
    return catalog;
}

std::string Catalog::kindNames()
{
    std::string text;
    for (auto& k : soundKinds()) text += (text.empty() ? "" : ", ") + std::string (k.id);
    return text;
}

void Catalog::setPlugins (std::vector<SoundEntry> all)
{
    plugins = std::move (all);
    isStale = true;
}

void Catalog::refresh()
{
    const int presetsNow = presets::revision(), packsNow = sampled::packsRevision();
    if (! isStale && presetsNow == presetsRevision && packsNow == packsRevision) return;
    presetsRevision = presetsNow;
    packsRevision = packsNow;
    isStale = false;
    items.clear();

    std::map<std::string, sampled::Sound> recordings;
    for (auto& pack : sampled::installedPacks()) for (auto& sound : pack.sounds) recordings[sound.id] = std::move (sound);
    std::set<std::string> played;                       // by presets that are in the list

    for (auto& p : presets::all())
    {
        if (devices::findType (p.device) == nullptr) continue;
        Item item { entryFor (p, idOf (p)), {}, orderOf (p), true };
        item.isListed = item.entry.canHear;

        for (auto& id : presets::recordingsOf (p))
            if (const auto found = recordings.find (id); found != recordings.end())
            {
                item.entry.isRough = item.entry.isRough || found->second.isRough;
                item.entry.file = found->second.file;
                if (! p.isFactory) continue;
                played.insert (id);
                p.tags += " " + found->second.name + " " + found->second.words;     // the search has to find it by these too
            }

        item.preset = std::move (p);
        items.push_back (std::move (item));
    }

    for (auto& [id, sound] : recordings)
    {
        auto p = presetFor (sound);
        Item item { entryFor (p, id), {}, orderOf (p), ! played.contains (id) };
        item.entry.isRough = sound.isRough;
        item.entry.file = sound.file;
        item.preset = std::move (p);
        items.push_back (std::move (item));
    }

    // The bare ones, to make a sound of one's own with, come behind those that are ready.
    constexpr int behindPresets = 1000000, behindDevices = 2000000;

    for (auto& type : devices::catalog())
    {
        Preset p;
        p.name = type.name;
        p.device = type.id;
        p.tags = type.searchWords;
        Item item { entryFor (p, p.device), p, behindPresets, true };
        if (presets::needsSound (type.id)) { item.entry.canHear = false; item.entry.whyNot = "it plays what it is given, such as a sample"; }
        items.push_back (std::move (item));
    }

    for (auto& plugin : plugins)
    {
        Preset p;
        p.name = plugin.name;
        for (auto& word : plugin.words) p.tags += word + " ";
        items.push_back ({ plugin, std::move (p), behindDevices, true });
    }

    std::ranges::stable_sort (items, [] (const Item& a, const Item& b)
    {
        const auto rank = [] (const Item& i) { return std::tuple (placeOfKind (i.entry.kind), i.entry.isRough, i.order); };
        if (rank (a) != rank (b)) return rank (a) < rank (b);
        return toJuce (a.entry.name).compareNatural (toJuce (b.entry.name)) < 0;
    });

    places.clear();
    for (std::size_t i = 0; i < items.size(); ++i) places.emplace (toJuce (items[i].entry.id).toLowerCase(), i);
}

const Catalog::Item* Catalog::itemFor (std::string_view id) const
{
    const auto found = places.find (toJuce (id).toLowerCase());
    return found != places.end() ? &items[found->second] : nullptr;
}

SoundEntry Catalog::entryOf (const Item& item) const
{
    auto entry = item.entry;
    entry.isFavorite = favorites.contains (entry.id);
    return entry;
}

std::vector<SoundEntry> Catalog::sorted (std::vector<std::pair<int, const Item*>> found) const
{
    // What is less polished comes last, however well its name fits.
    std::ranges::stable_sort (found, [] (auto& a, auto& b) { return std::pair (a.second->entry.isRough, -a.first) < std::pair (b.second->entry.isRough, -b.first); });
    std::vector<SoundEntry> result;
    for (auto& [fit, item] : found) result.push_back (entryOf (*item));
    return result;
}

std::vector<SoundEntry> Catalog::search (std::string_view query, std::string_view kind)
{
    refresh();
    std::vector<std::pair<int, const Item*>> found;
    for (auto& i : items)
        if (i.isListed && isWanted (i.entry, kind))
            if (const int fit = presets::fit (i.preset, query); fit > 0) found.emplace_back (fit + (isSame (i.entry.second, query) ? 20 : 0), &i);      // a piano is what "piano" asks for first
    return sorted (std::move (found));
}

std::vector<SoundEntry> Catalog::closest (std::string_view query, std::string_view kind)
{
    refresh();
    std::vector<std::pair<int, const Item*>> found;
    int most = 1;

    for (auto& i : items)
        if (const int fit = i.isListed && isWanted (i.entry, kind) ? presets::partialFit (i.preset, query) : 0; fit / presets::perFittingWord >= most)
        {
            most = fit / presets::perFittingWord;
            found.emplace_back (fit, &i);
        }

    std::erase_if (found, [&] (auto& f) { return f.first / presets::perFittingWord < most; });
    return sorted (std::move (found));
}

std::optional<SoundEntry> Catalog::find (std::string_view id)
{
    refresh();
    const auto* item = itemFor (id);
    if (item == nullptr)
        if (const auto now = currentName (id); now != id) item = itemFor (now);
    return item != nullptr ? std::optional (entryOf (*item)) : std::nullopt;
}

Result<SoundEntry> Catalog::choose (std::string_view wanted)
{
    if (auto entry = find (wanted)) return *entry;

    // Among things of one name, what is ready to play goes before a bare recording, and that before effects.
    std::vector<const Item*> found;
    const auto rankOf = [] (const Item& i) { return i.entry.kind == effectKind ? 2 : i.preset.device == "instrument" && i.entry.id != idOf (i.preset) ? 1 : 0; };

    for (const auto& name : { std::string (wanted), currentName (wanted) })
        if (found.empty())
            for (auto& i : items) if (isSame (i.entry.name, name)) found.push_back (&i);

    if (! found.empty())
    {
        const int best = rankOf (**std::ranges::min_element (found, {}, [&] (auto* i) { return rankOf (*i); }));
        std::erase_if (found, [&] (auto* i) { return rankOf (*i) != best; });
    }

    if (found.size() == 1) return found.front()->entry;
    std::string names;

    if (found.empty())
    {
        auto close = closest (wanted);
        for (std::size_t i = 0; i < std::min<std::size_t> (close.size(), 3); ++i) names += (names.empty() ? "" : ", ") + close[i].name;
        return Error { "there is no sound '" + std::string (wanted) + "'" + (names.empty() ? "" : "; close to it: " + names) + ". read(\"sounds('warm piano', kind=keys)\") finds them" };
    }

    for (auto* i : found) names += (names.empty() ? "'" : " or '") + i->entry.id + "'";
    return Error { "there are several sounds called '" + std::string (wanted) + "'; write " + names };
}

std::vector<SoundEntry> Catalog::neighbors (std::string_view id)
{
    std::vector<SoundEntry> result;
    const auto entry = find (id);
    if (! entry) return result;
    for (auto& i : items) if (i.entry.id == entry->id || (i.isListed && i.entry.kind == entry->kind && i.entry.canHear)) result.push_back (entryOf (i));
    return result;
}

std::map<int, std::string> Catalog::keyNames (std::string_view id)
{
    std::map<int, std::string> names;
    const auto entry = find (id);
    if (! entry || entry->type != Type::kit) return names;

    const auto& preset = itemFor (entry->id)->preset;
    if (preset.device == "kit") for (auto& pad : dsp::kit::pads) names[pad.key] = juce::String (pad.name.data(), pad.name.size()).toLowerCase().toStdString();

    for (auto& recording : presets::recordingsOf (preset))
        if (const auto sound = sampled::findSound (recording))
            if (const auto text = sampled::readSfz (sound->file, sound->folder))
            {
                for (auto& [key, name] : sampled::kitKeys (*text)) names[key] = name;
                if (names.empty())
                    for (int key = text->lowestKey; key <= text->highestKey; ++key) if (text->ownKeys[(std::size_t) key]) names[key] = notation::printPitch (key);
            }

    return names;
}

std::optional<presets::Preset> Catalog::presetOf (std::string_view id)
{
    const auto entry = find (id);
    if (! entry || entry->type == Type::plugin) return {};
    return itemFor (entry->id)->preset;
}
}
