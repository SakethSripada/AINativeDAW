#include "SoundSearch.h"
#include "base/AudioFileTypes.h"
#include <numeric>
#include <unordered_set>

namespace daw::library
{
namespace
{
std::vector<std::string> splitWords (const juce::String& words)
{
    std::vector<std::string> result;
    for (auto& w : juce::StringArray::fromTokens (words.toLowerCase(), " _-,", {}))
    {
        // Names are known without their ending, which people may type or paste.
        const auto word = w.contains (".") && juce::File::createFileWithoutCheckingPath ("/" + w).hasFileExtension (audiofiles::extensions) ? w.upToLastOccurrenceOf (".", false, false) : w;
        if (word.isNotEmpty()) result.push_back (word.toStdString());
    }
    return result;
}

/** 0 when every word starts a word of the name, 1 when all are in the name, 2 when they are
    anywhere, and nothing if one is missing. */
std::optional<int> rank (const Sound& sound, const std::vector<std::string>& words)
{
    const auto nameLength = sound.text.find ('\n');
    int worst = 0;

    for (auto& word : words)
    {
        const auto at = sound.text.find (word);
        if (at == std::string::npos) return {};
        const bool startsWord = at == 0 || ! std::isalnum ((unsigned char) sound.text[at - 1]);
        worst = std::max (worst, at >= nameLength ? 2 : startsWord ? 0 : 1);
    }

    return worst;
}

bool isInFolders (const Sound& s, const SoundQuery& q)     { return q.folders.empty() || q.folders[(std::size_t) s.folder]; }

bool fits (const Sound& s, const SoundQuery& q)
{
    if (! isInFolders (s, q)) return false;
    if (q.type == "loop" ? ! s.facts.isLoop : q.type == "one shot" ? s.facts.isLoop : ! q.type.empty() && q.type != s.facts.type) return false;
    if (q.tempo && (! s.facts.tempo || *s.facts.tempo < q.tempo->getStart() || *s.facts.tempo > q.tempo->getEnd())) return false;
    return ! q.key || (s.facts.key && s.facts.key->root == q.key->root && s.facts.key->isMinor == q.key->isMinor);
}

std::vector<const Sound*> searchFor (const SoundIndex& index, const SoundQuery& q, const std::vector<std::string>& words)
{
    std::array<std::vector<const Sound*>, 3> ranked;
    for (auto& s : index.sounds)
        if (fits (s, q))
            if (const auto r = rank (s, words)) ranked[(std::size_t) *r].push_back (&s);

    auto& all = ranked[0];
    for (std::size_t i = 1; i < ranked.size(); ++i) all.insert (all.end(), ranked[i].begin(), ranked[i].end());
    return std::move (all);
}

/** How many letters have to be added, left out or replaced to turn one word into the other. */
int distance (std::string_view a, std::string_view b)
{
    std::vector<int> row (b.size() + 1);
    std::iota (row.begin(), row.end(), 0);

    for (std::size_t i = 1; i <= a.size(); ++i)
    {
        int diagonal = std::exchange (row[0], (int) i);
        for (std::size_t j = 1; j <= b.size(); ++j)
            diagonal = std::exchange (row[j], std::min ({ row[j] + 1, row[j - 1] + 1, diagonal + (a[i - 1] == b[j - 1] ? 0 : 1) }));
    }

    return row.back();
}

/** The most similar word in the text of any sound that counts, or nothing if none is close. */
std::string similarWord (const SoundIndex& index, const SoundQuery& q, const std::string& wanted)
{
    std::unordered_set<std::string_view> seen;
    std::string_view best;
    int nearest = wanted.size() < 3 ? 0 : wanted.size() < 6 ? 1 : 2;

    for (auto& s : index.sounds)
    {
        if (! isInFolders (s, q)) continue;
        const std::string_view text (s.text);

        for (std::size_t start = 0; start < text.size();)
        {
            auto end = start;
            while (end < text.size() && std::isalpha ((unsigned char) text[end])) ++end;
            const auto word = text.substr (start, end - start);
            start = end + 1;
            if (word.size() + 2 < wanted.size() || word.size() > wanted.size() + 2 || ! seen.insert (word).second) continue;
            if (const int d = distance (word, wanted); d < nearest || (d == nearest && best.empty() && d > 0)) { nearest = d; best = word; }
        }
    }

    return std::string (best);
}

template <class Value>
std::vector<Value> mostCommon (const std::map<Value, int>& counts, std::size_t most)
{
    std::vector<std::pair<Value, int>> sorted (counts.begin(), counts.end());
    std::stable_sort (sorted.begin(), sorted.end(), [] (auto& a, auto& b) { return a.second > b.second; });
    std::vector<Value> values;
    for (std::size_t i = 0; i < std::min (most, sorted.size()); ++i) values.push_back (sorted[i].first);
    return values;
}
}

void organize (SoundIndex& index)
{
    index.byType.clear();
    index.tree.clear();
    for (auto& folder : index.folders) index.tree.push_back ({ folder.getFileName(), {}, {}, 0 });

    for (std::size_t i = 0; i < index.sounds.size(); ++i)
    {
        const auto& sound = index.sounds[i];
        index.byType[sound.facts.isLoop ? "loop" : sound.facts.type].push_back (i);

        const auto& root = index.folders[(std::size_t) sound.folder];
        const auto parent = sound.file().getParentDirectory();
        auto* place = &index.tree[(std::size_t) sound.folder];
        ++place->count;

        if (parent != root)
            for (auto& name : juce::StringArray::fromTokens (parent.getRelativePathFrom (root), "/\\", {}))
            {
                // Its neighbors come one after another, so it is nearly always the last.
                auto next = std::find_if (place->directories.rbegin(), place->directories.rend(), [&] (auto& d) { return d.name == name; });
                place = next != place->directories.rend() ? &*next : &place->directories.emplace_back (Directory { name, {}, {}, 0 });
                ++place->count;
            }

        place->sounds.push_back (i);
    }
}

SoundsFound search (const SoundIndex& index, const SoundQuery& q)
{
    auto words = splitWords (q.words);
    SoundsFound found { searchFor (index, q, words), {} };
    if (! found.sounds.empty() || words.empty()) return found;

    bool isChanged = false;
    for (auto& word : words)
        if (std::none_of (index.sounds.begin(), index.sounds.end(), [&] (auto& s) { return isInFolders (s, q) && s.text.find (word) != std::string::npos; }))
        {
            const auto similar = similarWord (index, q, word);
            if (similar.empty()) return found;
            word = similar;
            isChanged = true;
        }

    if (! isChanged) return found;
    found.sounds = searchFor (index, q, words);
    if (! found.sounds.empty()) for (auto& word : words) found.instead << (found.instead.isEmpty() ? "" : " ") << juce::String::fromUTF8 (word.c_str());
    return found;
}

CommonFacts commonFacts (const std::vector<const Sound*>& sounds, std::size_t most)
{
    std::map<std::string, int> types;
    std::map<int, int> tempos, keys;

    for (auto* s : sounds)
    {
        if (! s->facts.type.empty()) ++types[s->facts.type];
        if (s->facts.tempo) ++tempos[juce::roundToInt (*s->facts.tempo)];
        if (s->facts.key) ++keys[s->facts.key->root * 2 + (s->facts.key->isMinor ? 1 : 0)];
    }

    CommonFacts common { mostCommon (types, most), mostCommon (tempos, most), {} };
    for (int k : mostCommon (keys, most)) common.keys.push_back ({ k / 2, k % 2 == 1 });
    return common;
}

std::optional<LoopFacts> loopFacts (const SoundFacts& facts, double seconds)
{
    if (seconds <= 0 || (! facts.isLoop && ! facts.tempo)) return {};

    if (facts.tempo)
    {
        // Loops are cut to whole beats, and their names round the tempo.
        const double beats = seconds * *facts.tempo / 60.0, whole = std::round (beats);
        return whole >= 1 && std::abs (beats - whole) < 0.1 ? LoopFacts { whole * 60.0 / seconds, whole } : LoopFacts { *facts.tempo, beats };
    }

    constexpr double slowest = 78, usualBar = 4;
    for (double bars : { 1.0, 2.0, 4.0, 8.0, 16.0 })
        if (const double tempo = bars * usualBar * 60.0 / seconds; tempo >= slowest) return LoopFacts { tempo, bars * usualBar };
    return {};
}
}
