#include "BrowserTree.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
namespace
{
bool isInstrument (const devices::DeviceType& type)
{
    // Asking needs a device, and they aren't cheap to make.
    static std::map<std::string_view, bool> known;
    const auto [place, isNew] = known.try_emplace (type.id, false);
    if (isNew) place->second = type.create()->isInstrument();
    return place->second;
}

juce::String toJuceText (std::string_view text)     { return juce::String::fromUTF8 (text.data(), (int) text.size()); }

bool hasAll (const juce::String& text, const juce::StringArray& words)
{
    return std::all_of (words.begin(), words.end(), [&] (auto& w) { return text.containsIgnoreCase (w); });
}
}

juce::String soundDetail (const library::Sound& s)
{
    if (s.facts.tempo) return juce::String (juce::roundToInt (*s.facts.tempo));
    if (s.seconds <= 0) return {};
    if (s.seconds < 60) return juce::String (s.seconds, s.seconds < 10 ? 1 : 0) + " s";
    const int seconds = juce::roundToInt (s.seconds);
    return juce::String (seconds / 60) + ":" + juce::String (seconds % 60).paddedLeft ('0', 2);
}

void BrowserTree::setSounds (library::SoundIndexPtr i, std::vector<library::SoundLibrary::Folder> f)
{
    list.clear();                       // its rows point into the old index
    found = {};
    index = std::move (i);
    folders = std::move (f);
}

void BrowserTree::setProjectFiles (std::vector<juce::File> files, int missing)
{
    used = std::move (files);
    numMissing = missing;
}

void BrowserTree::rebuild()
{
    list.clear();
    found = {};
    common = {};
    shelf = PresetShelf();
    plugins = plugins::PluginLibrary::of (engine).byMaker();

    if (numMissing > 0)
        list.push_back ({ BrowserRow::Type::missing, "locate", numMissing == 1 ? juce::String ("1 file missing") : juce::String (numMissing) + " files missing" });

    if (query.isEmpty())
    {
        common = library::commonFacts (search (*index, {}).sounds, 3);
        listEverything();
    }
    else
    {
        found = search (*index, query);
        common = library::commonFacts (found.sounds, 3);
        listFound();
    }

    // What the search is narrowed to already isn't a suggestion.
    std::erase (common.types, query.type);
    if (query.tempo) common.tempos.clear();
    if (query.key) common.keys.clear();
}

void BrowserTree::toggle (const BrowserRow& branch)
{
    const auto id = branch.id;          // rebuilding deletes the row
    if (open.erase (id) == 0) open.insert (id);
    rebuild();
}

//==============================================================================
bool BrowserTree::addBranch (const juce::String& id, const juce::String& text, Icon icon, int depth, const juce::String& detail)
{
    const bool isOpen = open.contains (id);
    list.push_back ({ BrowserRow::Type::branch, id, text, detail, icon, depth, isOpen });
    return isOpen;
}

void BrowserTree::addSound (const library::Sound& s, int depth)
{
    BrowserRow row { BrowserRow::Type::item, {}, s.name, soundDetail (s), Icon::waveform, depth };
    row.sound = &s;
    list.push_back (std::move (row));
}

void BrowserTree::addDevices (bool instruments, int depth, const juce::StringArray& words)
{
    std::string_view category;

    for (auto& type : devices::catalog())
        if (isInstrument (type) == instruments && hasAll (toJuceText (type.name) + " " + toJuceText (type.description) + " " + toJuceText (type.searchWords), words))
        {
            // There are many effects, and few instruments.
            if (! instruments && words.isEmpty() && std::exchange (category, type.category) != type.category)
                list.push_back ({ BrowserRow::Type::heading, {}, toJuceText (type.category), {}, Icon::none, depth });

            BrowserRow row { BrowserRow::Type::item, {}, toJuceText (type.name), {}, instruments ? Icon::piano : Icon::settings, depth };
            row.device = &type;
            list.push_back (std::move (row));
        }
}

void BrowserTree::addPlugins (int depth, const juce::StringArray& words)
{
    for (auto& maker : plugins)
    {
        const auto fits = [&] (const juce::PluginDescription& p) { return hasAll (maker.name + " " + p.name + " " + nameOf (plugins::kindOf (p)), words); };

        // By maker, unless something is searched for or there is only one.
        const bool hasBranch = words.isEmpty() && plugins.size() > 1;
        if (hasBranch && ! addBranch ("plugins/" + maker.name, maker.name, Icon::none, depth, juce::String (maker.plugins.size()))) continue;
        for (auto& p : maker.plugins)
            if (fits (p)) addPlugin (p, hasBranch ? nameOf (plugins::kindOf (p)) : maker.name, hasBranch ? depth + 1 : depth);
    }
}

void BrowserTree::addPlugin (const juce::PluginDescription& p, const juce::String& detail, int depth)
{
    BrowserRow row { BrowserRow::Type::item, {}, p.name, detail, p.isInstrument ? Icon::piano : Icon::cable, depth };
    row.plugin = &p;
    list.push_back (std::move (row));
}

/** Built-in devices and plugins that the user marked. */
void BrowserTree::addFavorites (int depth)
{
    const auto& library = plugins::PluginLibrary::of (engine);

    for (auto& type : devices::catalog())
        if (library.isFavorite (plugins::PluginLibrary::favoriteId (type.id)))
        {
            BrowserRow row { BrowserRow::Type::item, {}, toJuceText (type.name), {}, isInstrument (type) ? Icon::piano : Icon::settings, depth };
            row.device = &type;
            list.push_back (std::move (row));
        }

    for (auto& maker : plugins)
        for (auto& p : maker.plugins)
            if (library.isFavorite (p)) addPlugin (p, maker.name, depth);
}

void BrowserTree::addPreset (const PresetShelf::Entry& e, int depth)
{
    BrowserRow row { BrowserRow::Type::item, {}, e.name, e.missing.isEmpty() ? e.detail : juce::String ("needs a pack"), Icon::package, depth };
    row.preset = &e;
    row.device = devices::findType (e.preset.device);
    list.push_back (std::move (row));
}

/** By what they sound like or do. Where there are many, their kinds open too. */
void BrowserTree::addPresets()
{
    std::optional<bool> isEffect;

    for (auto& c : shelf.categories())
    {
        if (c.id != PresetShelf::own && std::exchange (isEffect, c.isEffect) != c.isEffect)
            list.push_back ({ BrowserRow::Type::heading, {}, c.isEffect ? "To shape a sound" : "To play", {}, Icon::none, 1 });

        const auto id = "presets/" + toJuceText (c.id);
        if (! addBranch (id, c.name, Icon::none, 1, juce::String (c.count))) continue;

        constexpr int few = 12;
        if (c.count <= few || c.kinds.size() < 2)
            for (int i : c.all()) addPreset (shelf[i], 2);
        else
            for (auto& kind : c.kinds)
                if (const auto name = kind.name.isNotEmpty() ? kind.name : juce::String ("Other"); addBranch (id + "/" + name, name, Icon::none, 2, juce::String (kind.entries.size())))
                    for (int i : kind.entries) addPreset (shelf[i], 3);
    }
}

void BrowserTree::addDirectory (const library::Directory& directory, const juce::String& id, int depth)
{
    for (auto& child : directory.directories)
        if (const auto childId = id + "/" + child.name; addBranch (childId, child.name, Icon::folder, depth, juce::String (child.count)))
            addDirectory (child, childId, depth + 1);

    for (auto i : directory.sounds) addSound (index->sounds[i], depth);
}

void BrowserTree::listEverything()
{
    if (addBranch ("sounds", "Sounds", Icon::waveform, 0))
    {
        const auto addType = [&] (const std::string& type, const juce::String& text)
        {
            const auto sounds = index->byType.find (type);
            if (sounds != index->byType.end() && addBranch ("sounds/" + toJuce (type), text, Icon::none, 1, juce::String (sounds->second.size())))
                for (auto i : sounds->second) addSound (index->sounds[i], 2);
        };

        for (auto& type : library::soundTypes()) addType (type.id, type.plural);
        addType ("loop", "Loops");
        addType ("", "Other");

        if (folders.empty())                list.push_back ({ BrowserRow::Type::action, addFolder, "Add a folder of sounds", {}, Icon::plus, 1 });
        else if (! index->isComplete)       list.push_back ({ BrowserRow::Type::note, {}, "Reading folders", {}, Icon::none, 1 });
        else if (index->sounds.empty())     list.push_back ({ BrowserRow::Type::note, {}, "No audio in your folders", {}, Icon::none, 1 });
    }

    if (addBranch ("presets", "Presets", Icon::package, 0, juce::String (shelf.entries().size()))) addPresets();

    list.push_back ({ BrowserRow::Type::gap });
    if (addBranch ("instruments", "Instruments", Icon::piano, 0)) addDevices (true, 1, {});
    if (addBranch ("effects", "Effects", Icon::settings, 0)) addDevices (false, 1, {});

    const auto numBlocked = plugins::PluginLibrary::of (engine).blocked().size();
    if ((! plugins.empty() || numBlocked > 0) && addBranch ("plugins", "Plugins", Icon::cable, 0))
    {
        addPlugins (1, {});
        if (numBlocked > 0) list.push_back ({ BrowserRow::Type::note, {}, juce::String (numBlocked) + " blocked; Find plugins tells why", {}, Icon::none, 1 });
    }

    if (plugins::PluginLibrary::of (engine).hasFavorites() && addBranch ("favorites", "Favorites", Icon::none, 0)) addFavorites (1);

    list.push_back ({ BrowserRow::Type::gap });
    if (addBranch ("project", "This project", Icon::music, 0))
    {
        if (used.empty()) list.push_back ({ BrowserRow::Type::note, {}, "No audio files used", {}, Icon::none, 1 });
        for (auto& file : used)
        {
            BrowserRow row { BrowserRow::Type::item, {}, file.getFileNameWithoutExtension(), {}, Icon::waveform, 1 };
            row.file = file;
            list.push_back (std::move (row));
        }
    }

    if (addBranch ("folders", "Your folders", Icon::folder, 0))
    {
        for (std::size_t i = 0; i < folders.size(); ++i)
        {
            // The index can still be the one from before a folder was added or removed.
            const auto place = std::find (index->folders.begin(), index->folders.end(), folders[i].file);
            const auto* directory = place != index->folders.end() && ! index->tree.empty() ? &index->tree[(std::size_t) (place - index->folders.begin())] : nullptr;
            const auto id = "folders/" + folders[i].file.getFullPathName();
            const bool isOpen = addBranch (id, folders[i].file.getFileName(), Icon::folder, 1, directory != nullptr ? juce::String (directory->count) : juce::String());
            list.back().file = folders[i].file;
            if (isOpen && directory != nullptr) addDirectory (*directory, id, 2);
        }

        list.push_back ({ BrowserRow::Type::action, addFolder, "Add folder", {}, Icon::plus, 1 });
    }
}

void BrowserTree::listFound()
{
    // Chips only say something about sounds.
    const bool isForAll = query.type.empty() && ! query.tempo && ! query.key;
    if (isForAll)
    {
        const auto words = juce::StringArray::fromTokens (query.words, false);
        addDevices (true, 0, words);
        addDevices (false, 0, words);
        addPlugins (0, words);
    }

    // The user's own come before the presets that everyone has, unless there are so many that nobody would find those.
    constexpr std::size_t few = 25;
    const bool areFirst = found.sounds.size() <= few && found.instead.isEmpty();
    const auto addSounds = [this] { for (auto* s : found.sounds) addSound (*s, 0); };
    if (areFirst) addSounds();

    if (isForAll)
    {
        const auto presets = shelf.search (query.words);
        for (int i : presets) addPreset (shelf[i], 0);

        const auto closest = list.empty() && found.sounds.empty() ? shelf.closest (query.words) : std::vector<int>();
        if (! closest.empty()) list.push_back ({ BrowserRow::Type::heading, {}, "None has all of these words. The closest:" });
        for (int i : closest) addPreset (shelf[i], 0);
    }

    if (! areFirst) addSounds();
}

std::optional<BrowserItem> BrowserTree::itemAt (int number) const
{
    if (number < 0 || number >= (int) list.size() || list[(std::size_t) number].type != BrowserRow::Type::item) return {};
    const auto& row = list[(std::size_t) number];
    BrowserItem item;
    item.name = row.text;

    if (row.device != nullptr)
    {
        item.kind = row.preset != nullptr ? BrowserItem::Kind::preset : BrowserItem::Kind::device;
        item.device = row.device->id;
        item.isInstrument = row.preset != nullptr ? row.preset->isInstrument : isInstrument (*row.device);
    }
    else if (row.plugin != nullptr)
    {
        item.kind = BrowserItem::Kind::device;
        item.device = row.plugin->createIdentifierString().toStdString();
        item.isInstrument = row.plugin->isInstrument;
    }
    else if (row.sound != nullptr)
    {
        item.file = row.sound->file();
        item.facts = row.sound->facts;
        item.seconds = row.sound->seconds;
    }
    else
    {
        item.file = row.file;
        item.facts = library::factsFrom (row.file.getParentDirectory().getFileName() + "/" + row.text);
    }

    return item;
}
}
