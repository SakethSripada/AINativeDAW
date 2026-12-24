#include "Packs.h"
#include "base/OldNames.h"
#include "sampled/SfzText.h"
#include <algorithm>
#include <cstdlib>
#include <mutex>
#include <nlohmann/json.hpp>
#include <sstream>

namespace daw::sampled
{
namespace fs = std::filesystem;
using nlohmann::json;

namespace
{
std::mutex folderLock;
fs::path chosenFolder;

std::string lowerCase (std::string_view text)
{
    std::string result (text);
    std::transform (result.begin(), result.end(), result.begin(), [] (char c) { return c >= 'A' && c <= 'Z' ? (char) (c + 32) : c; });
    return result;
}

/** One line of an entry. Anyone may have written it, so it is kept short and free of control characters. */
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
        pack.sounds.push_back (std::move (sound));
    }

    for (auto& entry : listIn (content, "credits"))
    {
        Credit credit { textIn (entry, "work"), textIn (entry, "author"), textIn (entry, "license", formerly ("licence")), textIn (entry, "source"), {} };
        const auto file = findInside (folder, folder, textIn (entry, "licenseFile", formerly ("licenceFile")));
        if (! file) return wrong (file.error().message);
        credit.licenceFile = *file;
        pack.credits.push_back (std::move (credit));
    }

    return pack;
}

std::vector<Pack> installedPacks()
{
    std::vector<Pack> packs;
    std::error_code problem;

    for (auto entry = fs::directory_iterator (packFolder(), problem); ! problem && entry != fs::directory_iterator(); entry.increment (problem))
        if (std::error_code ignored; fs::is_regular_file (entry->path() / "pack.json", ignored))
            if (auto pack = readPack (entry->path())) packs.push_back (std::move (*pack));

    std::sort (packs.begin(), packs.end(), [] (auto& a, auto& b) { return a.name != b.name ? a.name < b.name : a.id < b.id; });
    return packs;
}

Result<Sound> findSound (std::string_view given)
{
    const auto wanted = lowerCase (given);
    const auto slash = given.find ('/');

    if (slash != std::string_view::npos)
    {
        // Only this pack is read. It must be a name, and not a way to another folder.
        const auto id = std::string (given.substr (0, slash));
        const auto folder = packFolder() / id;
        std::error_code ignored;

        if (id.empty() || id == ".." || id == "." || id.find ('\\') != std::string::npos || ! fs::is_regular_file (folder / "pack.json", ignored))
            return Error { std::string (given.substr (slash + 1)) + " isn't installed. It belongs to the sound pack '" + id + "'" + whereTheyGo (", which goes into ") };

        const auto pack = readPack (folder);
        if (! pack) return pack.error();
        for (auto& sound : pack->sounds)
            if (lowerCase (sound.id) == wanted) return sound;

        return Error { "the sound pack " + pack->name + " has no " + std::string (given.substr (slash + 1)) };
    }

    std::vector<Sound> found;
    for (auto& pack : installedPacks())
        for (auto& sound : pack.sounds)
            if (lowerCase (sound.name) == wanted) found.push_back (sound);

    if (found.size() == 1) return found.front();
    if (found.empty()) return Error { "no installed sound is called " + std::string (given) };
    return Error { "there are several sounds with this name: " + found[0].id + " and " + found[1].id };
}

std::vector<Sound> searchSounds (std::string_view given)
{
    const auto words = wordsIn (given);
    std::vector<Sound> found;

    for (auto& pack : installedPacks())
        for (auto& sound : pack.sounds)
        {
            const auto all = lowerCase (sound.id + " " + sound.category + " " + sound.words);
            if (std::all_of (words.begin(), words.end(), [&] (auto& word) { return all.find (word) != std::string::npos; })) found.push_back (std::move (sound));
        }

    return found;
}

std::string listSounds (std::string_view words)
{
    std::string text;
    for (auto& sound : searchSounds (words))
        text += (text.empty() ? "'" : "\n'") + sound.id + "': " + sound.category + (sound.words.empty() ? "" : ", " + sound.words);

    if (! text.empty()) return text;
    return installedPacks().empty() ? "no sound packs are installed" + whereTheyGo ("; they go into ") : "no installed sound has these words";
}

std::string creditsText()
{
    std::string text;

    for (auto& pack : installedPacks())
    {
        text += (text.empty() ? "" : "\n\n") + pack.name;
        for (auto& c : pack.credits)
            text += "\n" + c.work + (c.author.empty() ? "" : " by " + c.author) + ", " + c.licence + (c.source.empty() ? "" : ", " + c.source);
    }

    return text;
}
}
