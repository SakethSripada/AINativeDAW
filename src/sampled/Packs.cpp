#include "Packs.h"
#include "base/OldNames.h"
#include "sampled/SfzText.h"
#include <algorithm>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <optional>
#include <sstream>

namespace daw::sampled
{
namespace fs = std::filesystem;
using nlohmann::json;

namespace
{
std::mutex folderLock;
fs::path chosenFolder, applicationFolder;

std::string lowerCase (std::string_view text)
{
    std::string result (text);
    std::transform (result.begin(), result.end(), result.begin(), [] (char c) { return c >= 'A' && c <= 'Z' ? (char) (c + 32) : c; });
    return result;
}

/** One line of an entry. Anyone may have written it, so it is kept short and free of control characters.
    The old name is for packs that were made while it was spelled that way. */
std::string textIn (const json& entry, const char* name, const char* oldName = nullptr)
{
    if (! entry.is_object()) return {};
    const auto found = entry.find (oldName != nullptr && ! entry.contains (name) ? oldName : name);
    if (found == entry.end() || ! found->is_string()) return {};
    auto text = found->get<std::string>().substr (0, 500);
    std::erase_if (text, [] (unsigned char c) { return c < 0x20; });
    return text;
}

/** An empty list if there is none. */
const json& listIn (const json& entry, const char* name)
{
    static const json none = json::array();
    const auto found = entry.find (name);
    return found != entry.end() && found->is_array() ? *found : none;
}

std::vector<std::string> wordsIn (std::string_view text)
{
    std::istringstream stream (lowerCase (text));
    std::vector<std::string> words;
    for (std::string word; stream >> word;) words.push_back (word);
    return words;
}

/** In the order in which they count. */
std::vector<fs::path> allFolders()
{
    std::vector<fs::path> folders;
    {
        const std::scoped_lock hold (folderLock);
        if (! applicationFolder.empty()) folders.push_back (applicationFolder);
    }
    if (const auto own = packFolder(); ! own.empty()) folders.push_back (own);
    return folders;
}

bool isPack (const fs::path& folder)
{
    std::error_code ignored;
    return fs::is_regular_file (folder / "pack.json", ignored);
}

/** What was read before, unless pack.json is another one by now. Lists ask for the same few packs hundreds of times. */
Result<std::shared_ptr<const Pack>> knownPack (const fs::path& folder)
{
    struct Known { fs::file_time_type changed; std::uintmax_t size = 0; std::shared_ptr<const Pack> pack; };
    static std::mutex lock;
    static std::map<fs::path, Known> all;

    std::error_code problem;
    const auto file = folder / "pack.json";
    const auto changed = fs::last_write_time (file, problem);
    const auto size = problem ? 0 : fs::file_size (file, problem);

    if (! problem)
    {
        const std::scoped_lock hold (lock);
        if (const auto found = all.find (folder); found != all.end() && found->second.changed == changed && found->second.size == size) return found->second.pack;
    }

    auto read = readPack (folder);
    if (! read) return read.error();
    auto pack = std::make_shared<const Pack> (std::move (*read));
    const std::scoped_lock hold (lock);
    if (! problem) all[folder] = { changed, size, pack };
    return pack;
}

std::vector<std::shared_ptr<const Pack>> allPacks()
{
    std::vector<std::shared_ptr<const Pack>> packs;

    for (auto& folder : allFolders())
    {
        std::error_code problem;
        for (auto entry = fs::directory_iterator (folder, problem); ! problem && entry != fs::directory_iterator(); entry.increment (problem))
            if (isPack (entry->path()))
                if (auto pack = knownPack (entry->path()); pack && std::ranges::none_of (packs, [&] (auto& other) { return other->id == (*pack)->id; })) packs.push_back (*pack);
    }

    std::ranges::sort (packs, [] (auto& a, auto& b) { return a->name != b->name ? a->name < b->name : a->id < b->id; });
    return packs;
}

/** Nothing if no folder has been chosen, rather than a sentence that ends in the middle. */
std::string whereTheyGo (const std::string& before)
{
    const auto folder = packFolder();
    return folder.empty() ? "" : before + utf8 (folder);
}
}

void setPackFolder (const fs::path& folder)
{
    const std::scoped_lock hold (folderLock);
    chosenFolder = folder;
}

fs::path packFolder()
{
    const std::scoped_lock hold (folderLock);
    if (! chosenFolder.empty()) return chosenFolder;
    const auto* folder = std::getenv ("DAW_SOUNDS");
    return folder != nullptr ? fs::path (folder) : fs::path();
}

void setApplicationPackFolder (const fs::path& folder)
{
    const std::scoped_lock hold (folderLock);
    applicationFolder = folder;
}

fs::path packsThatCameWith (const fs::path& program)
{
    const auto folder = program.parent_path();
    std::error_code ignored;
    for (auto& place : { folder / "Sounds", folder.parent_path() / "Resources" / "Sounds" })
        if (fs::is_directory (place, ignored)) return place;
    return {};
}

bool belongsToApplication (const std::string& packId)
{
    const std::scoped_lock hold (folderLock);
    return ! applicationFolder.empty() && isPack (applicationFolder / packId);
}

Result<Pack> readPack (const fs::path& folder)
{
    const auto name = utf8 (folder.filename());
    const auto wrong = [&] (const std::string& why) { return Error { "the pack " + name + " can't be used: " + why }; };
    const auto text = readWholeFile (folder / "pack.json", 4 << 20);
    if (! text) return wrong (text.error().message);
    const auto content = json::parse (*text, nullptr, false);
    if (! content.is_object()) return wrong ("pack.json is not a list of its sounds");

    // The folder's name is the pack's, so that there are never two of one.
    Pack pack { name, textIn (content, "name"), textIn (content, "version"), folder, {}, {} };
    if (pack.name.empty()) pack.name = name;

    for (auto& entry : listIn (content, "sounds"))
    {
        Sound sound { {}, textIn (entry, "name"), textIn (entry, "category"), textIn (entry, "words"), {}, folder };
        if (sound.name.empty()) return wrong ("one of its sounds has no name");
        const auto file = findInside (folder, folder, textIn (entry, "file"));
        if (! file) return wrong (file.error().message);
        sound.id = name + "/" + sound.name;
        sound.file = *file;
        sound.isRough = entry.contains ("rough") && entry["rough"] == true;
        pack.sounds.push_back (std::move (sound));
    }

    for (auto& entry : listIn (content, "credits"))
    {
        Credit credit { textIn (entry, "work"), textIn (entry, "author"), textIn (entry, "license", formerly ("licence")), textIn (entry, "source"), {} };
        const auto file = findInside (folder, folder, textIn (entry, "licenseFile", formerly ("licenceFile")));
        if (! file) return wrong (file.error().message);
        credit.licenseFile = *file;
        pack.credits.push_back (std::move (credit));
    }

    return pack;
}

std::vector<Pack> installedPacks()
{
    std::vector<Pack> packs;
    for (auto& pack : allPacks()) packs.push_back (*pack);
    return packs;
}

int packsRevision()
{
    // Keeping them makes sure that a new pack never gets the address of an old one.
    static std::mutex lock;
    static std::vector<std::shared_ptr<const Pack>> last;
    static int revision = 0;

    auto now = allPacks();
    const std::scoped_lock hold (lock);
    if (now != last)
    {
        last = std::move (now);
        ++revision;
    }

    return revision;
}

Result<Sound> findSound (std::string_view given)
{
    const auto wanted = lowerCase (given);
    const auto slash = given.find ('/');

    if (slash != std::string_view::npos)
    {
        // Only this pack is read. It must be a name, and not a way to another folder.
        const auto id = std::string (given.substr (0, slash)), name = std::string (given.substr (slash + 1));
        const bool isName = ! id.empty() && id != ".." && id != "." && id.find ('\\') == std::string::npos;
        std::optional<Error> problem;

        for (auto& folder : isName ? allFolders() : std::vector<fs::path>())
        {
            if (! isPack (folder / id)) continue;
            const auto pack = knownPack (folder / id);
            if (pack)
                for (auto& sound : (*pack)->sounds)
                    if (lowerCase (sound.id) == wanted) return sound;
            if (! problem) problem = pack ? Error { "the sound pack " + (*pack)->name + " has no " + name } : pack.error();
        }

        return problem ? *problem : Error { name + " isn't installed. It belongs to the sound pack '" + id + "'" + whereTheyGo (", which goes into ") };
    }

    std::vector<Sound> found;
    for (auto& pack : allPacks())
        for (auto& sound : pack->sounds)
            if (lowerCase (sound.name) == wanted) found.push_back (sound);

    if (found.size() == 1) return found.front();
    if (found.empty()) return Error { "no installed sound is called " + std::string (given) };
    return Error { "there are several sounds with this name: " + found[0].id + " and " + found[1].id };
}

std::vector<Sound> searchSounds (std::string_view given)
{
    const auto words = wordsIn (given);
    std::vector<Sound> found;

    for (auto& pack : allPacks())
        for (auto& sound : pack->sounds)
        {
            const auto all = lowerCase (sound.id + " " + sound.category + " " + sound.words);
            if (std::all_of (words.begin(), words.end(), [&] (auto& word) { return all.find (word) != std::string::npos; })) found.push_back (sound);
        }

    std::ranges::stable_partition (found, [] (auto& sound) { return ! sound.isRough; });
    return found;
}

std::string listSounds (std::string_view words)
{
    std::string text;
    for (auto& sound : searchSounds (words))
        text += (text.empty() ? "'" : "\n'") + sound.id + "': " + sound.category + (sound.words.empty() ? "" : ", " + sound.words) + (sound.isRough ? ", less polished" : "");

    if (! text.empty()) return text;
    return allPacks().empty() ? "no sound packs are installed" + whereTheyGo ("; they go into ") : "no installed sound has these words";
}

std::string creditsText()
{
    std::string text;

    for (auto& pack : allPacks())
    {
        text += (text.empty() ? "" : "\n\n") + pack->name;
        for (auto& c : pack->credits)
            text += "\n" + c.work + (c.author.empty() ? "" : " by " + c.author) + ", " + c.license + (c.source.empty() ? "" : ", " + c.source);
    }

    return text;
}
}
