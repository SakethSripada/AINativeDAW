#include "FileImport.h"
#include "sampled/SfzText.h"
#include <algorithm>
#include <array>
#include <map>
#include <set>

namespace daw::sampled
{
namespace
{
constexpr int firstDrumKey = 36;

std::optional<int> keyOf (std::string_view word)
{
    if (word.size() < 2 || word.size() > 4) return {};
    const char letter = (char) (word[0] | 32);
    if (letter < 'a' || letter > 'g') return {};
    constexpr std::array steps { 9, 11, 0, 2, 4, 5, 7 };
    int key = steps[(std::size_t) (letter - 'a')];
    word.remove_prefix (1);
    if (word[0] == '#') { ++key; word.remove_prefix (1); }
    else if (word[0] == 'b' && word.size() > 1) { --key; word.remove_prefix (1); }
    const bool isBelow = word.starts_with ('-');
    if (isBelow) word.remove_prefix (1);
    if (word.size() != 1 || word[0] < '0' || word[0] > '9') return {};
    key += 12 * ((isBelow ? '0' - word[0] : word[0] - '0') + 1);
    return key >= 0 && key < 128 ? std::optional (key) : std::nullopt;
}

/** The number after one of these beginnings, as in rr2, or 0. */
int numberAfter (const std::string& word, std::initializer_list<std::string_view> beginnings)
{
    for (auto b : beginnings)
        if (word.size() > b.size() && word.size() < b.size() + 4 && word.starts_with (b)
            && std::all_of (word.begin() + (std::ptrdiff_t) b.size(), word.end(), [] (char c) { return c >= '0' && c <= '9'; }))
            return std::stoi (word.substr (b.size()));

    return 0;
}
}

NameParts partsOfName (std::string_view name)
{
    static const std::map<std::string, int, std::less<>> loudness { { "ppp", 1 }, { "pp", 2 }, { "p", 3 }, { "soft", 3 }, { "quiet", 3 }, { "mp", 4 }, { "med", 5 }, { "medium", 5 },
                                                                    { "mf", 6 }, { "f", 7 }, { "loud", 7 }, { "hard", 7 }, { "ff", 8 }, { "fff", 9 } };
    NameParts parts;
    std::string word;

    for (std::size_t i = 0; i <= name.size(); ++i)
    {
        const char c = i < name.size() ? name[i] : ' ';
        const bool isLetter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');

        // A dash belongs to an octave below zero, as in C-1, and separates words everywhere else.
        const bool isMinus = c == '-' && ! word.empty() && word.size() < 3 && i + 1 < name.size() && name[i + 1] == '1' && (i + 2 == name.size() || name[i + 2] == '_' || name[i + 2] == ' ');
        if (isLetter || c == '#' || isMinus) { word += c; continue; }
        if (const auto key = keyOf (word)) parts.key = key;
        std::transform (word.begin(), word.end(), word.begin(), [] (char l) { return l >= 'A' && l <= 'Z' ? (char) (l + 32) : l; });
        if (const auto found = loudness.find (word); found != loudness.end()) parts.loudness = found->second;
        if (const int layer = numberAfter (word, { "v", "vl", "vel" }); layer > 0) parts.loudness = layer;
        if (const int repeat = numberAfter (word, { "rr", "r", "var" }); repeat > 0) parts.repeat = repeat;
        word.clear();
    }

    return parts;
}

Status addFiles (PackWriter& pack, const std::string& name, const std::vector<SampleFile>& files)
{
    if (files.empty()) return Error { "there are no files" };
    const auto title = fileNameFor (name);
    std::map<int, std::map<int, std::vector<std::pair<int, std::string>>>> keys;       // by key, loudness and repeat
    std::vector<std::string> unpitched;
    std::set<std::string> used;

    for (auto& f : files)
    {
        const auto stem = utf8 (f.file.stem());
        const auto type = utf8 (f.file.extension());
        auto path = title + "/" + fileNameFor (stem) + type;
        for (int copy = 2; ! used.insert (path).second; ++copy) path = title + "/" + fileNameFor (stem) + " " + std::to_string (copy) + type;
        if (auto status = pack.copy (f.file, path); ! status) return status;

        const auto parts = partsOfName (stem);
        if (const auto key = parts.key ? parts.key : f.heardKey) keys[std::clamp (*key, 0, 127)][parts.loudness].emplace_back (parts.repeat, path);
        else unpitched.push_back (path);
    }

    std::string text = "<global> ampeg_release=0.3\n";

    for (auto place = keys.begin(); place != keys.end(); ++place)
    {
        const int low = place == keys.begin() ? std::max (0, place->first - 12) : (std::prev (place)->first + place->first) / 2 + 1;
        const int high = std::next (place) == keys.end() ? std::min (127, place->first + 12) : (place->first + std::next (place)->first) / 2;
        int layer = 0;

        for (auto& [loudness, repeats] : place->second)
        {
            const int numLayers = (int) place->second.size(), from = layer * 128 / numLayers, to = (layer + 1) * 128 / numLayers - 1;
            std::sort (repeats.begin(), repeats.end());
            ++layer;

            for (std::size_t i = 0; i < repeats.size(); ++i)
                text += "<region> sample=" + repeats[i].second + "\nlokey=" + std::to_string (low) + " hikey=" + std::to_string (high) + " pitch_keycenter=" + std::to_string (place->first)
                          + " lovel=" + std::to_string (from) + " hivel=" + std::to_string (to)
                          + (repeats.size() > 1 ? " seq_length=" + std::to_string (repeats.size()) + " seq_position=" + std::to_string (i + 1) : "") + "\n";
        }
    }

    // Drum hits go where no pitch is, and each plays to its end.
    int key = firstDrumKey;
    std::sort (unpitched.begin(), unpitched.end());

    for (auto& path : unpitched)
    {
        while (key < 128 && ! keys.empty() && key >= keys.begin()->first - 12 && key <= keys.rbegin()->first + 12) ++key;
        if (key > 127) return Error { "there are more files than keys" };
        text += "<region> sample=" + path + "\nkey=" + std::to_string (key++) + " loop_mode=one_shot\n";
    }

    if (auto status = pack.write (title + ".sfz", text); ! status) return status;
    pack.add (Sound { {}, title, unpitched.size() > files.size() / 2 ? "drums" : "keys", "own", {}, {} }, title + ".sfz");
    return Ok {};
}
}
