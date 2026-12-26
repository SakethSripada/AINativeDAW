#include "SoundRows.h"
#include "devices/Catalog.h"
#include "library/PresetWords.h"
#include "library/SoundKinds.h"
#include "ui/support/Workspace.h"
#include "ui/theme/DeviceLook.h"
#include "ui/theme/Kinds.h"
#include <regex>

namespace daw::ui
{
namespace
{
using Type = SoundRow::Type;
constexpr std::size_t fewEnough = 12;               // that a kind lists its sounds without dividing them
constexpr std::size_t mostRecorded = 16;            // that are made ahead beside those next to the chosen one
constexpr std::size_t mostElsewhere = 20;           // of what a search finds on other pages

juce::String capitalized (const juce::String& s)    { return s.substring (0, 1).toUpperCase() + s.substring (1); }

juce::String nameOfSecond (SoundRows::Page page, const std::string& second)
{
    if (second.empty()) return page == SoundRows::Page::effects ? "Single effects" : "Other";
    if (page == SoundRows::Page::effects)
        if (const auto* c = presets::findCategory (second)) return toJuce (c->title);
    return capitalized (toJuce (presets::shownWord (second)));
}

/** Presets are sorted by what they do, and bare effects by their device's category, which has a word of its own. */
bool isPlugin (const library::SoundEntry& e)        { return e.type == library::SoundEntry::Type::plugin; }
bool isEffect (const library::SoundEntry& e)        { return e.kind == library::effectKind; }

/** What plays only what it is given, such as an empty sampler, is found by name but isn't offered as a sound. */
std::vector<library::SoundEntry> offered (std::string_view kind)
{
    auto all = library::Catalog::get().search ({}, kind);
    std::erase_if (all, [] (auto& e) { return ! e.canHear && ! isPlugin (e); });
    return all;
}

/** Without a tempo that the detail beside it says as well. */
juce::String nameOfFile (const library::Sound& s)
{
    static const std::regex tempo ("[ _-]*\\b[0-9]{2,3} ?bpm\\b", std::regex::icase);
    if (! s.facts.tempo) return s.name;
    const auto name = toJuce (std::regex_replace (s.name.toStdString(), tempo, "")).trim();
    return name.isNotEmpty() ? name : s.name;
}

Icon iconOfFile (const library::SoundFacts& f)      { return f.isLoop ? Icon::loop : Icon::waveform; }
}

juce::String soundDetail (const library::SoundFacts& facts, double seconds)
{
    if (const auto loop = library::loopFacts (facts, seconds))
    {
        const double bars = loop->beats / 4;
        const auto tempo = juce::String (juce::roundToInt (loop->tempo)) + " BPM";
        const bool isWhole = bars >= 1 && std::abs (bars - std::round (bars)) < 0.02;
        return (isWhole ? juce::String (juce::roundToInt (bars)) + (juce::roundToInt (bars) == 1 ? " bar  " : " bars  ") : juce::String()) + tempo;
    }

    if (facts.tempo) return juce::String (juce::roundToInt (*facts.tempo)) + " BPM";
    if (seconds <= 0) return {};
    if (seconds < 60) return juce::String (seconds, seconds < 10 ? 1 : 0) + " s";
    const int whole = juce::roundToInt (seconds);
    return juce::String (whole / 60) + ":" + juce::String (whole % 60).paddedLeft ('0', 2);
}

std::string missingKind (const std::set<std::string>& kindsInSong)
{
    for (auto* kind : { "drums", "bass", "keys", "synth" }) if (! kindsInSong.contains (kind)) return kind;
    return {};
}

void SoundRows::setSounds (library::SoundIndexPtr i, std::vector<library::SoundLibrary::Folder> f)
{
    found = {};                         // it points into the old index
    index = std::move (i);
    folders = std::move (f);
}

void SoundRows::setProjectFiles (std::vector<juce::File> files, int missing)
{
    used = std::move (files);
    numMissing = missing;
}

//==============================================================================
bool SoundRows::fits (const library::SoundEntry& e) const
{
    const auto has = [&] (const std::string& word) { return word.empty() || std::ranges::find (e.words, word) != e.words.end(); };
    if (! query.device.empty() && ! e.id.starts_with (query.device + "/")) return false;
    return (query.second.empty() || e.second == query.second) && has (query.feel) && has (query.style);
}

SoundRows::Entries SoundRows::entriesOf (const std::string& place, Page page) const
{
    auto& catalog = library::Catalog::get();
    const auto words = query.words().toStdString();
    if (page == Page::sounds && place != "plugins") return words.empty() ? offered (place) : catalog.search (words, place);
    auto all = page == Page::effects ? catalog.search (words, library::effectKind) : catalog.search (words);
    if (place == "plugins") std::erase_if (all, [this] (auto& e) { return ! isPlugin (e) || (isEffect (e) && ! query.takesEffects); });
    return all;
}

std::vector<SoundRows::Place> SoundRows::places (Page page) const
{
    auto& catalog = library::Catalog::get();
    std::vector<Place> result;
    const auto add = [&] (std::string id, int count) { result.push_back ({ id, toJuce (kindLook (id).name), count }); };

    const auto countKept = [&] (const std::vector<std::string>& ids)
    {
        return (int) std::ranges::count_if (ids, [&] (auto& id) { const auto e = catalog.find (id); return e ? isEffect (*e) == (page == Page::effects) : page != Page::effects && soundAt (id) != nullptr; });
    };

    if (page == Page::sounds || page == Page::effects)
    {
        if (const int n = countKept (kept.favorites()); n > 0) add ("favorites", n);
        if (const int n = countKept (kept.recent()); n > 0) add ("recent", n);
    }

    if (page == Page::sounds)
    {
        std::map<std::string, int> counts;
        int numPlugins = 0;
        for (auto& e : offered ({})) if (! isPlugin (e)) ++counts[e.kind]; else if (query.takesEffects || ! isEffect (e)) ++numPlugins;
        for (auto& kind : kindLooks()) if (const int n = counts[std::string (kind.id)]; n > 0) add (std::string (kind.id), n);
        add ("plugins", numPlugins);
    }

    return result;
}

std::vector<SoundRows::Place> SoundRows::seconds (Page page, const std::string& kind) const
{
    std::vector<Place> result;
    for (auto& e : offered (page == Page::effects ? library::effectKind : std::string_view (kind)))
    {
        if (isPlugin (e)) continue;
        const auto place = std::ranges::find (result, e.second, &Place::id);
        if (place != result.end()) ++place->count;
        else result.push_back ({ e.second, nameOfSecond (page, e.second), 1 });
    }

    // Effects as they are come first, and those that only change notes last. Among sounds, what most people look for comes first,
    // and what has no name of its own is a rest.
    if (page == Page::effects) std::ranges::stable_sort (result, {}, [] (auto& p) { return p.id.empty() ? 0 : p.id == "notes" ? 2 : 1; });
    else std::ranges::stable_sort (result, {}, [] (auto& p) { return p.id == "kit" || p.id == "piano" || p.id == "guitar" ? 0 : p.id.empty() ? 2 : 1; });
    return result;
}

const library::Sound* SoundRows::soundAt (const std::string& path) const
{
    const auto wanted = toJuce (path);
    const auto place = std::ranges::find (index->sounds, wanted, &library::Sound::path);
    return place != index->sounds.end() ? &*place : nullptr;
}

//==============================================================================
void SoundRows::clear()
{
    list.clear();
    found = {};
    common = {};
    if (numMissing > 0 && query.page == Page::project)
        list.push_back ({ Type::missing, "locate", numMissing == 1 ? juce::String ("1 file missing") : juce::String (numMissing) + " files missing" });
}

bool SoundRows::addBranch (std::string id, const juce::String& text, Icon icon, int depth, int count, juce::Colour color)
{
    const bool isOpen = open.contains (toJuce (id));
    list.push_back ({ Type::branch, std::move (id), text, juce::String (count), icon, color, depth, isOpen });
    return isOpen;
}

void SoundRows::addHeading (const juce::String& text, int depth)    { list.push_back ({ Type::heading, {}, text, {}, Icon::none, {}, depth }); }
void SoundRows::addNote (const juce::String& text, int depth)       { list.push_back ({ Type::note, {}, text, {}, Icon::none, {}, depth }); }

void SoundRows::addEntry (const library::SoundEntry& e, int depth, bool showsKind)
{
    const auto& look = kindLook (isPlugin (e) ? "plugins" : e.kind);
    const bool isPlain = isEffect (e) && ! isPlugin (e);
    SoundRow row { Type::item, {}, toJuce (e.name), {}, isPlain ? Icon::settings : look.icon, isPlain ? color::text2 : look.color, depth, false, e.isFavorite, LibraryItem::of (e) };

    juce::StringArray words;
    if (isPlugin (e)) words.add (e.words.empty() ? juce::String() : toJuce (e.words.front()));
    else if (showsKind && ! e.second.empty()) words.add (nameOfSecond (isEffect (e) ? Page::effects : Page::sounds, e.second));
    for (auto& w : e.words) if (words.size() < (showsKind ? 2 : 3)) words.addIfNotAlreadyThere (toJuce (presets::shownWord (w)), true);
    row.detail = words.joinIntoString (", ");

    // Nothing says better what an effect is for.
    if (const auto* type = isPlain ? devices::findType (e.id) : nullptr)
    {
        const auto& device = DeviceLook::of (type->id);
        row.detail = toJuce (type->description);
        row.glyph = device.glyph;
        row.color = device.accent;
    }
    list.push_back (std::move (row));
}

/** Those that we find rough ourselves are there too, but never in the way. */
void SoundRows::addEntries (const Entries& entries, int depth, bool showsKind)
{
    for (auto& e : entries) if (! e.isRough) addEntry (e, depth, showsKind);
    if (std::ranges::none_of (entries, &library::SoundEntry::isRough)) return;
    addHeading ("More", depth);
    for (auto& e : entries) if (e.isRough) addEntry (e, depth, showsKind);
}

void SoundRows::addSound (const library::Sound& s, int depth)
{
    list.push_back ({ Type::item, {}, nameOfFile (s), soundDetail (s.facts, s.seconds), iconOfFile (s.facts), color::text2, depth, false, kept.isFavorite (s.path.toStdString()), LibraryItem::of (s) });
}

/** Sounds that are gone, such as those of a removed folder, are passed over. */
void SoundRows::addKept (const std::vector<std::string>& ids, Page page, int depth)
{
    for (auto& id : ids)
    {
        if (const auto e = library::Catalog::get().find (id)) { if (isEffect (*e) == (page == Page::effects)) addEntry (*e, depth, true); }
        else if (const auto* s = soundAt (id); s != nullptr && page != Page::effects) addSound (*s, depth);
    }
}

void SoundRows::addKind (const std::string& kind, int depth)
{
    const auto page = query.page;
    const auto entries = entriesOf (kind, page);
    const auto divisions = seconds (page, kind);
    if (entries.size() <= fewEnough || divisions.size() < 2) return addEntries (entries, depth, false);

    for (auto& division : divisions)
        if (addBranch (kind + "/" + division.id, division.name, Icon::none, depth, division.count))
        {
            Entries inside;
            std::ranges::copy_if (entries, std::back_inserter (inside), [&] (auto& e) { return e.second == division.id && ! isPlugin (e); });
            addEntries (inside, depth + 1, false);
        }
}

void SoundRows::addDirectory (const library::Directory& directory, const std::string& id, int depth)
{
    for (auto& child : directory.directories)
        if (const auto childId = id + "/" + child.name.toStdString(); addBranch (childId, child.name, Icon::folder, depth, (int) child.count))
            addDirectory (child, childId, depth + 1);

    for (auto i : directory.sounds) addSound (index->sounds[i], depth);
}

//==============================================================================
void SoundRows::listSounds()
{
    for (auto& place : places (Page::sounds))
    {
        const auto& look = kindLook (place.id);
        if (! addBranch (place.id, place.name, look.icon, 0, place.count, look.color)) continue;
        if (place.id == "favorites")    addKept (kept.favorites(), Page::sounds, 1);
        else if (place.id == "recent")  addKept (kept.recent(), Page::sounds, 1);
        else if (place.id == "plugins")
        {
            addPlugins (entriesOf (place.id, Page::sounds), "plugins/", 1);
        }
        else addKind (place.id, 1);
    }
}

void SoundRows::listSamples()
{
    common = library::commonFacts (library::search (*index, {}).sounds, 3);

    const auto addType = [&] (const std::string& type, const juce::String& text, Icon icon)
    {
        const auto sounds = index->byType.find (type);
        if (sounds != index->byType.end() && ! sounds->second.empty() && addBranch ("samples/" + type, text, icon, 0, (int) sounds->second.size()))
            for (auto i : sounds->second) addSound (index->sounds[i], 1);
    };

    addType ("loop", "Loops", Icon::loop);
    for (auto& type : library::soundTypes()) addType (type.id, type.plural, Icon::waveform);
    addType ("", "Other", Icon::waveform);

    const auto addFolders = [&] (const char* heading, bool areOfPacks)
    {
        if (std::ranges::none_of (folders, [&] (auto& f) { return f.pack.isNotEmpty() == areOfPacks; })) return;
        addHeading (heading);
        for (auto& f : folders) if (f.pack.isNotEmpty() == areOfPacks) addSoundFolder (f);
    };
    addFolders ("Included", true);
    addFolders ("Your folders", false);

    if (folders.empty())            addNote ("No folders");
    else if (! index->isComplete)   addNote ("Reading folders");
    else if (index->sounds.empty()) addNote ("No audio in your folders");
    list.push_back ({ Type::action, addFolder, "Add a folder", {}, Icon::plus });
}

void SoundRows::addSoundFolder (const library::SoundLibrary::Folder& f)
{
    // The index can still be the one from before a folder was added or removed.
    const auto place = std::ranges::find (index->folders, f.file);
    const auto* directory = place != index->folders.end() && ! index->tree.empty() ? &index->tree[(std::size_t) (place - index->folders.begin())] : nullptr;
    const auto id = "folders/" + f.file.getFullPathName().toStdString();
    const bool isOpen = addBranch (id, f.pack.isNotEmpty() ? f.pack : f.file.getFileName(), Icon::folder, 0, directory != nullptr ? (int) directory->count : 0);
    list.back().folder = f.file;
    if (isOpen && directory != nullptr) addDirectory (*directory, id, 1);
}

void SoundRows::listEffects()
{
    for (auto& place : places (Page::effects))
        if (addBranch ("effects/" + place.id, place.name, kindLook (place.id).icon, 0, place.count, kindLook (place.id).color))
            addKept (place.id == "favorites" ? kept.favorites() : kept.recent(), Page::effects, 1);

    const auto entries = entriesOf ({}, Page::effects);
    for (auto& division : seconds (Page::effects, {}))
        if (addBranch ("effects/" + division.id, division.name, Icon::settings, 0, division.count))
        {
            Entries inside;
            std::ranges::copy_if (entries, std::back_inserter (inside), [&] (auto& e) { return e.second == division.id && ! isPlugin (e); });
            addEntries (inside, 1, false);
        }

    Entries plugins;
    std::ranges::copy_if (entries, std::back_inserter (plugins), isPlugin);
    if (addBranch ("effects/plugins", "Plugins", Icon::plug, 0, (int) plugins.size())) addPlugins (plugins, "effects/plugins/", 1);
}

/** In a tree. By maker if they are many, and below them what finds more. */
void SoundRows::addPlugins (const Entries& plugins, const std::string& id, int depth)
{
    constexpr std::size_t few = 12;
    std::map<std::string, Entries> makers;
    for (auto& e : plugins) makers[e.words.empty() ? std::string() : e.words.front()].push_back (e);

    if (plugins.size() <= few || makers.size() < 2) for (auto& e : plugins) addEntry (e, depth, false);
    else
        for (auto& [maker, entries] : makers)
            if (addBranch (id + maker, maker.empty() ? juce::String ("Unknown maker") : toJuce (maker), Icon::none, depth, (int) entries.size()))
                for (auto& e : entries) addEntry (e, depth + 1, false);

    addPluginActions (plugins.empty(), depth);
}

void SoundRows::addPluginActions (bool isFirstSearch, int depth)
{
    list.push_back ({ Type::action, findPlugins, isFirstSearch ? "Find installed plugins" : "Look for new plugins", {}, Icon::search, {}, depth });
    list.push_back ({ Type::action, pluginFolders, "Folders and blocked plugins", {}, Icon::folder, {}, depth });
}

void SoundRows::listProject()
{
    if (used.empty()) addNote ("No audio files in this song yet");
    for (auto& file : used)
    {
        auto item = LibraryItem::of (file);
        const auto icon = iconOfFile (item.facts);
        const auto detail = soundDetail (item.facts, item.seconds);
        list.push_back ({ Type::item, {}, item.name, detail, icon, color::text2, 0, false, false, std::move (item) });
    }
}

//==============================================================================
bool SoundRows::addFoundEntries (Page page, const juce::String& heading)
{
    const bool isOwnPage = query.page == page;
    auto entries = entriesOf (isOwnPage && query.place != "favorites" && query.place != "recent" ? query.place : std::string(), page);
    if (isOwnPage) std::erase_if (entries, [this] (auto& e) { return ! fits (e); });
    if (entries.empty()) return false;

    // Whoever asks for a reverb means the effect itself before one of its presets.
    if (page == Page::effects) std::ranges::stable_partition (entries, [] (auto& e) { return ! isPlugin (e) && e.id.find ('/') == std::string::npos; });

    if (heading.isNotEmpty())
    {
        addHeading (heading);
        if (entries.size() > mostElsewhere) entries.resize (mostElsewhere);
    }

    addEntries (entries, 0, true);
    return true;
}

void SoundRows::addFoundFiles (std::size_t most, const juce::String& heading)
{
    if (found.sounds.empty()) return;
    if (heading.isNotEmpty()) addHeading (heading);
    if (found.instead.isNotEmpty()) addNote ("Nothing for '" + query.words() + "'. Showing '" + found.instead + "'");
    for (std::size_t i = 0; i < std::min (most, found.sounds.size()); ++i) addSound (*found.sounds[i], 0);
}

/** This page first, then the others under headings. */
void SoundRows::listFound()
{
    // Other tempos and types are only asked for on the page of files.
    const auto page = query.page;
    auto asked = query.files;
    if (page != Page::samples) { asked = {}; asked.words = query.files.words; }
    found = library::search (*index, asked);
    common = library::commonFacts (found.sounds, 3);
    const bool hasWords = query.words().isNotEmpty();

    if (page == Page::samples)
    {
        addFoundFiles (found.sounds.size(), {});
        if (found.sounds.empty() && ! hasWords) addNote ("No file has all of these");
    }
    else if (page == Page::project)
    {
        for (auto& file : used) if (file.getFileName().containsIgnoreCase (query.words())) { auto item = LibraryItem::of (file); list.push_back ({ Type::item, {}, item.name, {}, Icon::waveform, color::text2, 0, false, false, item }); }
    }
    else if (! addFoundEntries (page, {}))
    {
        auto closest = hasWords ? library::Catalog::get().closest (query.words().toStdString(), page == Page::effects ? std::string (library::effectKind) : std::string()) : Entries();
        addNote (closest.empty() ? hasWords ? "Nothing for '" + query.words() + "'" : juce::String ("None has all of these") : juce::String ("None has all of these words. The closest:"));
        if (closest.size() > mostElsewhere) closest.resize (mostElsewhere);
        for (auto& e : closest) addEntry (e, 0, true);
    }

    if (! hasWords) return;
    if (page != Page::sounds && query.takesSounds)  (void) addFoundEntries (Page::sounds, "Sounds");
    if (page != Page::samples && query.takesSounds && found.instead.isEmpty()) addFoundFiles (mostElsewhere, "Samples");
    if (page != Page::effects && query.takesEffects) (void) addFoundEntries (Page::effects, "Effects");
    if (list.empty()) addNote ("Nothing for '" + query.words() + "'");
}

void SoundRows::listAsTree()
{
    clear();
    if (query.words().isNotEmpty() || query.isNarrowed()) listFound();
    else if (query.page == Page::sounds)    listSounds();
    else if (query.page == Page::samples)   listSamples();
    else if (query.page == Page::effects)   listEffects();
    else                                    listProject();

    // What the search is narrowed to already isn't a suggestion.
    std::erase (common.types, query.files.type);
    if (query.files.tempo) common.tempos.clear();
    if (query.files.key) common.keys.clear();
}

void SoundRows::listPlace()
{
    if (query.page == Page::samples || query.page == Page::project) return listAsTree();
    clear();
    if (query.words().isNotEmpty()) return listFound();

    if (query.place == "favorites" || query.place == "recent") addKept (query.place == "favorites" ? kept.favorites() : kept.recent(), query.page, 0);
    else
    {
        auto entries = entriesOf (query.place, query.page);
        std::erase_if (entries, [this] (auto& e) { return ! fits (e); });

        // Each sort has its heading, and all of it below that.
        const auto order = seconds (query.page, query.place);
        std::ranges::stable_sort (entries, {}, [&] (auto& e) { return std::pair (isPlugin (e), std::ranges::find (order, e.second, &Place::id) - order.begin()); });

        std::string before = "\n";
        Entries rough;
        for (auto& e : entries)
        {
            if (e.isRough) { rough.push_back (e); continue; }
            const auto group = isPlugin (e) ? std::string ("Plugins") : e.second;
            if (query.second.empty() && query.device.empty() && query.place != "plugins" && std::exchange (before, group) != group)
                addHeading (isPlugin (e) ? juce::String ("Plugins") : nameOfSecond (query.page, group));
            addEntry (e, 0, false);
        }
        if (! rough.empty()) addHeading ("More");
        for (auto& e : rough) addEntry (e, 0, true);
    }

    if (query.place == "plugins") addPluginActions (list.empty(), 0);
    if (list.empty()) addNote (query.isNarrowed() ? "None has all of these" : "Empty");
}

void SoundRows::toggle (int branch)
{
    const auto id = toJuce (list[(std::size_t) branch].id);
    if (open.erase (id) == 0) open.insert (id);
    listAsTree();
}

const LibraryItem* SoundRows::itemAt (int row) const
{
    return row >= 0 && row < (int) list.size() && list[(std::size_t) row].type == Type::item ? &list[(std::size_t) row].item : nullptr;
}

std::vector<library::SoundEntry> SoundRows::around (int row, int count) const
{
    std::vector<library::SoundEntry> result;
    const auto add = [&] (int i) { if (const auto* item = itemAt (i); item != nullptr && item->kind == LibraryItem::Kind::catalog) result.push_back (item->entry); };
    for (int i = row + 1; i < (int) list.size() && (int) result.size() < count; ++i)
    {
        add (i);
        if (i == row + 1) for (int above = row; --above >= 0;) if (itemAt (above) != nullptr) { add (above); break; }
    }

    for (std::size_t i = 0, numRecorded = 0; i < list.size() && numRecorded < mostRecorded; ++i)
        if (const auto* item = itemAt ((int) i); item != nullptr && ! item->entry.file.empty()) { add ((int) i); ++numRecorded; }
    return result;
}
}
