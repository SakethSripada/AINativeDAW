#include "PresetWords.h"
#include "base/OldNames.h"
#include "devices/Catalog.h"
#include <algorithm>

namespace daw::presets
{
namespace
{
constexpr std::string_view characterList[]
{
    "warm", "bright", "dark", "soft", "hard", "dirty", "clean", "thick", "thin", "wide", "mono", "deep", "airy", "metallic", "woody", "glassy",
    "hollow", "nasal", "vocal", "analog", "digital", "vintage", "lofi", "noisy", "detuned", "plucky", "short", "long", "evolving", "pulsing", "sad", "tense"
};

constexpr std::string_view genreList[]
{
    "trap", "drill", "plugg", "pluggnb", "rage", "hiphop", "boombap", "lofi", "rnb", "gfunk", "pop", "hyperpop", "house", "afro", "techno", "trance",
    "dnb", "garage", "dubstep", "futurebass", "ambient", "film"
};

/** Other names for the words above. The second is what to look for as well. */
constexpr std::pair<std::string_view, std::string_view> otherNames[]
{
    { "hihat", "hat" }, { "hh", "hat" }, { "bd", "kick" }, { "bassdrum", "kick" }, { "sd", "snare" }, { "rimshot", "rim" }, { "percussion", "perc" },
    { "drums", "drum" }, { "ep", "electric piano" }, { "epiano", "electric piano" }, { "keyboard", "keys" }, { "clavi", "clav" },
    { "reese", "bass detuned" }, { "neuro", "bass growl" }, { "yoy", "bass vowel" }, { "guitar", "pluck string" }, { "harp", "pluck string" },
    { "kalimba", "pluck mallet" }, { "marimba", "pluck mallet" }, { "violin", "strings" }, { "cello", "strings" }, { "orchestra", "strings" }, { "pizzicato", "strings plucked" },
    { "trumpet", "brass" }, { "horn", "brass" }, { "vox", "vocal" }, { "voice", "vocal" }, { "vocals", "vocal" }, { "singer", "vocal" }, { "choir", "vocal" },
    { "atmosphere", "texture" }, { "soundscape", "texture" }, { "uplifter", "riser" }, { "sweep", "riser" }, { "downlifter", "downer" }, { "boom", "impact" }, { "laser", "zap" },
    { "stab", "chords" }, { "chord", "chords" }, { "echo", "delay" }, { "verb", "reverb" }, { "distortion", "drive" }, { "overdrive", "drive" }, { "fuzz", "drive hard" },
    { "autotune", "tune" }, { "robot", "vocoder" }, { "bitcrusher", "crush" }, { "mastering", "master" }, { "equalizer", "eq" }, { "stutter", "motion" }, { "sidechain", "pump" },
    { "fat", "thick" }, { "muffled", "dark" }, { "punchy", "hard" }, { "gritty", "dirty" }, { "distorted", "dirty" }, { "dreamy", "airy" }, { "retro", "vintage" },
    { "mellow", "soft" }, { "scary", "tense" }, { "horror", "tense" }, { "chill", "lofi" }, { "cinematic", "film" }, { "edm", "house" }, { "hop", "hiphop" }, { "drumandbass", "dnb" }, { "drumnbass", "dnb" }
};

/** What people write where the files have one plain word. */
constexpr std::pair<std::string_view, std::string_view> shownWords[]
{
    { "lofi", "lo-fi" }, { "hiphop", "hip hop" }, { "boombap", "boom bap" }, { "rnb", "R&B" }, { "gfunk", "G-funk" }, { "pluggnb", "PluggnB" },
    { "dnb", "drum & bass" }, { "futurebass", "future bass" }, { "fm", "FM" }
};

/** Words that say nothing about a sound, from people who ask in whole sentences. */
constexpr std::string_view fillers[] { "a", "an", "the", "for", "with", "and", "of", "some", "sound", "sounds", "preset", "presets" };

/** In lower case and without hyphens: "Lo-Fi" is "lofi". */
std::string plain (std::string_view text)
{
    std::string result;
    for (const char c : text)
        if (c != '-' && c != '&') result += (char) std::tolower ((unsigned char) c);
    return result;
}

std::vector<std::string> wordsOf (std::string_view text)
{
    std::vector<std::string> words;
    std::string word;
    for (const char c : text)
    {
        if (std::string_view (" ,;+\t'\"").find (c) == std::string_view::npos) word += c;
        else if (! word.empty()) words.push_back (std::exchange (word, {}));
    }
    if (! word.empty()) words.push_back (word);
    return words;
}

bool isAmong (const std::string& word, std::string_view text)
{
    const auto words = wordsOf (plain (text));
    return std::find (words.begin(), words.end(), word) != words.end();
}

/** For words that are only half typed. */
bool beginsWord (const std::string& start, std::string_view text)
{
    const auto words = wordsOf (plain (text));
    return std::any_of (words.begin(), words.end(), [&] (auto& w) { return w.starts_with (start); });
}

bool isKnownWord (std::string_view word)
{
    return std::ranges::count (characterList, word) > 0 || std::ranges::count (genreList, word) > 0
            || std::ranges::any_of (otherNames, [&] (auto& n) { return n.first == word; });
}

/** Neighbors that are one word in the files become one: "hip hop" is hiphop, and "drum and bass" dnb. */
std::vector<std::string> withJoinedNames (const std::vector<std::string>& words)
{
    std::vector<std::string> result;

    for (std::size_t i = 0; i < words.size();)
    {
        std::size_t taken = 1;
        std::string best = words[i], joined = plain (words[i]);
        for (std::size_t n = 1; n < 3 && i + n < words.size(); ++n)
            if (joined += plain (words[i + n]); isKnownWord (joined)) { taken = n + 1; best = joined; }

        result.push_back (best);
        i += taken;
    }

    return result;
}

/** What there is to search in, from the most telling to the least. */
struct Fields
{
    std::string name, category, title, characters, genres, tags, device, others;

    explicit Fields (const Preset& p) : name (plain (p.name)), category (p.category), tags (p.tags)
    {
        for (auto& c : p.characters) characters += c + " ";
        for (auto& g : p.genres)     genres += g + " ";

        for (auto& c : categories()) if (c.name == categoryOf (p)) title = plain (c.title);

        const auto wordsFor = [] (const std::string& id)
        {
            const auto* type = devices::findType (id);
            return plain (id) + " " + (type != nullptr ? plain (type->name) : "") + " ";
        };
        device = wordsFor (p.device);
        for (auto& d : p.following) others += wordsFor (d.type);
    }

    int fit (const std::string& word, std::string_view field) const
    {
        const auto wants = [&] (std::string_view f) { return field.empty() || field == f; };
        if (wants ("category") && isAmong (word, category))     return field.empty() && isAmong (word, name) ? 9 : 8;
        if (wants ("character") && isAmong (word, characters))  return 6;
        if (wants ("genre") && isAmong (word, genres))          return 6;
        if (wants ("device") && device.starts_with (word + " ")) return 7;       // "reverb" itself comes before other kinds of it
        if (wants ("device") && isAmong (word, device))         return 6;       // before those that only have one in their chain
        if (wants ("name") && isAmong (word, name))             return 5;
        if (wants ("name") && name.find (word) != std::string::npos) return 3;
        if (field.empty() && plain (tags).find (word) != std::string::npos) return 3;
        if (wants ("category") && beginsWord (word, category)) return 2;
        if (field.empty() && isAmong (word, title)) return 2;
        if (wants ("device") && (device.find (word) != std::string::npos || others.find (word) != std::string::npos)) return 1;
        return 0;
    }

    /** Also tries the singular and other names. */
    int bestFit (const std::string& word, std::string_view field) const
    {
        int best = fitOrOtherName (word, field);
        if (word.size() > 3 && word.back() == 's') best = std::max (best, fitOrOtherName (word.substr (0, word.size() - 1), field));
        if (word.size() > 4 && word.ends_with ("es")) best = std::max (best, fitOrOtherName (word.substr (0, word.size() - 2), field));
        return best;
    }

private:
    int fitOrOtherName (const std::string& word, std::string_view field) const
    {
        int best = fit (word, field);

        for (auto& [other, meaning] : otherNames)
        {
            if (word != other) continue;
            int all = 100;
            for (auto& w : wordsOf (meaning)) all = std::min (all, fit (w, field));
            best = std::max (best, all);
        }

        return best;
    }
};

template <class List>
std::string listed (const List& list)
{
    std::string text;
    for (auto& word : list) text += (text.empty() ? "" : ", ") + std::string (word);
    return text;
}

Status checkList (const std::vector<std::string>& words, std::span<const std::string_view> known, std::string_view what)
{
    if (words.size() > 4) return Error { "a preset has up to four " + std::string (what) + "s" };
    for (auto& word : words)
        if (std::find (known.begin(), known.end(), word) == known.end())
            return Error { "'" + word + "' is not a " + std::string (what) + "; those are " + listed (known) };
    return Ok {};
}
}

const std::vector<Category>& categories()
{
    static const std::vector<Category> list
    {
        { "bass",    { "sub", "808", "detuned", "growl", "vowel", "wobble", "acid", "fm", "organ", "analog", "square", "rumble", "pluck" }, "Basses" },
        { "lead",    { "mono", "supersaw", "whistle", "flute", "sync", "chip", "rave", "distorted" }, "Leads" },
        { "pluck",   { "synth", "mallet", "string", "muted", "digital", "arp" }, "Plucks" },
        { "bell",    { "fm", "music box", "tubular", "glass", "chime" }, "Bells" },
        { "keys",    { "electric piano", "organ", "clav", "lofi", "digital", "piano" }, "Keys" },
        { "chords",  { "stab", "dub", "supersaw", "rave", "strum" }, "Chords" },
        { "pad",     { "warm", "dark", "bright", "moving", "gated", "choir" }, "Pads" },
        { "strings", { "ensemble", "short", "plucked" }, "Strings" },
        { "brass",   { "section", "hit" }, "Brass" },
        { "vocal",   { "choir", "chop", "formant" }, "Voices" },
        { "texture", { "drone", "noise", "chime", "pulse" }, "Textures" },
        { "film",    { "hit", "pulse" }, "Film" },
        { "fx",      { "riser", "downer", "impact", "zap", "siren", "reverse" }, "Risers and hits" },
        { "drum",    { "kick", "snare", "clap", "snap", "hat", "open hat", "rim", "tom", "perc", "cowbell", "cymbal", "kit" }, "Drums" },

        { "notes",    { "arp", "chord", "scale", "feel", "echo" }, "Note effects", true },
        { "mix",      { "vocal", "drum", "bass", "keys", "synth", "master", "lofi", "special" }, "Effect chains", true },
        { "voice",    { "tune", "harmony", "vocoder" }, "Vocals", true },
        { "tone",     { "cut", "boost", "character", "vowel" }, "Tone", true },
        { "dynamics", { "control", "punch", "glue", "crush", "loud" }, "Dynamics", true },
        { "drive",    { "warm", "tape", "hard", "fold", "crush", "parallel" }, "Drive", true },
        { "space",    { "room", "hall", "plate", "spring", "speaker", "ambient", "special" }, "Space", true },
        { "echo",     { "slap", "rhythm", "wide", "dub", "wash", "doubler" }, "Echoes", true },
        { "motion",   { "gate", "pump", "repeat", "halftime", "tape", "sweep" }, "Motion", true },
        { "modulation", { "chorus", "ensemble", "flanger", "phaser", "vibrato", "tremolo", "rotary", "shift", "ring" }, "Modulation", true },
        { "stereo",   { "wide", "narrow" }, "Stereo", true }
    };

    return list;
}

std::span<const std::string_view> characters()      { return characterList; }
std::span<const std::string_view> genres()          { return genreList; }

std::string_view shownWord (std::string_view word)
{
    const auto* found = std::ranges::find (shownWords, word, &std::pair<std::string_view, std::string_view>::first);
    return found != std::end (shownWords) ? found->second : word;
}

const Category* findCategory (std::string_view text)
{
    const auto space = text.find (' ');
    for (auto& c : categories())
        if (c.name == text.substr (0, space))
            return space == std::string_view::npos || std::find (c.kinds.begin(), c.kinds.end(), text.substr (space + 1)) != c.kinds.end() ? &c : nullptr;
    return nullptr;
}

std::string categoryOf (const Preset& p)            { return p.category.substr (0, p.category.find (' ')); }
std::string kindOf (const Preset& p)                { return p.category.find (' ') == std::string::npos ? "" : p.category.substr (p.category.find (' ') + 1); }

Status checkWords (const Preset& p)
{
    if (! p.category.empty() && findCategory (p.category) == nullptr)
    {
        if (const auto* c = findCategory (categoryOf (p))) return Error { "'" + p.category + "' is not a category; for " + std::string (c->name) + " the second word is one of " + listed (c->kinds) };
        std::vector<std::string_view> names;
        for (auto& c : categories()) names.push_back (c.name);
        return Error { "'" + p.category + "' is not a category; those are " + listed (names) };
    }

    if (auto status = checkList (p.characters, characters(), "character"); ! status) return status;
    return checkList (p.genres, genres(), "genre");
}

namespace
{
/** How many words fit, how many there are, and how well those fit in all. */
struct Fit { int fitting = 0, wanted = 0, total = 1; };

Fit fitOf (const Preset& p, std::string_view query)
{
    const Fields fields (p);
    Fit result;

    for (auto& part : withJoinedNames (wordsOf (query)))
    {
        const auto equals = part.find ('=');
        const auto field = equals == std::string::npos ? std::string() : plain (part.substr (0, equals));
        const auto word = plain (equals == std::string::npos ? part : part.substr (equals + 1));
        if (word.empty() || (field.empty() && std::find (std::begin (fillers), std::end (fillers), word) != std::end (fillers))) continue;
        const auto best = [&, in = field == "genres" ? "genre" : field] (const std::string& w) { return fields.bestFit (w, in); };
        const int here = std::max (best (word), best (currentName (word)));
        ++result.wanted;
        result.fitting += here > 0;
        result.total += here;
    }

    if (plain (query) == fields.name) result.total += 100;
    return result;
}
}

int fit (const Preset& p, std::string_view query)
{
    const auto found = fitOf (p, query);
    return found.fitting == found.wanted ? found.total : 0;
}

int partialFit (const Preset& p, std::string_view query)
{
    const auto found = fitOf (p, query);
    return found.fitting == 0 ? 0 : found.fitting * perFittingWord + found.total;
}
}
