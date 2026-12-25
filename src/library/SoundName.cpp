#include "SoundName.h"
#include <regex>

namespace daw::library
{
namespace
{
struct Word { const char* text; const char* type; };

constexpr Word typeWords[]
{
    { "kick", "kick" }, { "kickdrum", "kick" }, { "bassdrum", "kick" }, { "bd", "kick" },
    { "snare", "snare" }, { "snaredrum", "snare" }, { "sd", "snare" }, { "clap", "clap" }, { "snap", "clap" },
    { "openhat", "open hat" }, { "hatopen", "open hat" }, { "openhihat", "open hat" }, { "hihatopen", "open hat" }, { "ohh", "open hat" },
    { "hihat", "hat" }, { "hat", "hat" }, { "hh", "hat" }, { "chh", "hat" },
    { "rimshot", "rim" }, { "rim", "rim" }, { "tom", "tom" },
    { "cymbal", "cymbal" }, { "crash", "cymbal" }, { "ride", "cymbal" },
    { "percussion", "perc" }, { "perc", "perc" }, { "conga", "perc" }, { "bongo", "perc" }, { "shaker", "perc" }, { "tambourine", "perc" }, { "cowbell", "perc" },
    { "drum", "drums" }, { "break", "drums" }, { "breakbeat", "drums" },
    { "808", "808" }, { "808bass", "808" }, { "808sub", "808" }, { "bass", "bass" }, { "sub", "bass" },
    { "piano", "keys" }, { "rhodes", "keys" }, { "keys", "keys" }, { "organ", "keys" },
    { "guitar", "guitar" }, { "string", "strings" }, { "violin", "strings" }, { "cello", "strings" },
    { "brass", "brass" }, { "trumpet", "brass" }, { "horn", "brass" }, { "sax", "brass" }, { "flute", "wind" },
    { "pad", "pad" }, { "lead", "lead" }, { "pluck", "pluck" }, { "bell", "bell" }, { "synth", "synth" }, { "arp", "synth" }, { "chord", "chords" }, { "melody", "melody" },
    { "vocal", "vocal" }, { "vox", "vocal" }, { "acapella", "vocal" }, { "adlib", "vocal" }, { "voice", "vocal" },
    { "riser", "fx" }, { "impact", "fx" }, { "sweep", "fx" }, { "fx", "fx" }, { "sfx", "fx" }, { "foley", "fx" }, { "noise", "fx" }, { "texture", "fx" }, { "ambience", "fx" }
};

/** "HiHat_Open 02" becomes hi, hat, open, 02. */
juce::StringArray wordsOf (const juce::String& text)
{
    juce::StringArray words;
    juce::String word;
    juce::juce_wchar last = 0;

    for (auto p = text.getCharPointer(); ! p.isEmpty(); ++p)
    {
        const auto c = *p;
        using F = juce::CharacterFunctions;
        const bool isNew = ! F::isLetterOrDigit (c) || F::isDigit (c) != F::isDigit (last) || (F::isUpperCase (c) && F::isLowerCase (last));
        if (isNew && word.isNotEmpty()) { words.add (word.toLowerCase()); word.clear(); }
        if (F::isLetterOrDigit (c)) word << juce::String::charToString (c);
        last = c;
    }

    if (word.isNotEmpty()) words.add (word.toLowerCase());
    return words;
}

/** The last word that names a type is the noun: a "kick bass" is a bass. Two words may be one
    name, as in "open hat". */
std::string typeIn (juce::StringArray words)
{
    // The style says nothing about what plays.
    for (int i = words.size() - 2; --i >= 0;)
        if ((words[i] == "drum" || words[i] == "drums") && (words[i + 1] == "and" || words[i + 1] == "n") && words[i + 2] == "bass") words.removeRange (i, 3);

    const auto typeOf = [] (juce::String word) -> std::string
    {
        for (int i = 0; i < 2; ++i)
        {
            for (auto& w : typeWords) if (word == w.text) return w.type;
            if (! word.endsWithChar ('s')) break;
            word = word.dropLastCharacters (1);
        }
        return {};
    };

    for (int i = words.size(); --i >= 0;)
    {
        if (i > 0) if (const auto type = typeOf (words[i - 1] + words[i]); ! type.empty()) return type;
        if (i > 1) if (const auto type = typeOf (words[i - 2] + words[i - 1] + words[i]); ! type.empty()) return type;
        if (const auto type = typeOf (words[i]); ! type.empty()) return type;
    }

    return {};
}

std::optional<MusicalKey> keyIn (const std::string& name)
{
    // A letter alone says too little: "Take A". So it needs a sharp, a flat or a scale.
    static const std::regex pattern ("(?:^|[^A-Za-z#])([A-G])([#b]?)[ _-]?(minor|major|min|maj|Min|Maj|MIN|MAJ|m)?(?![A-Za-z#])");

    for (std::sregex_iterator i (name.begin(), name.end(), pattern), end; i != end; ++i)
        if ((*i)[2].length() > 0 || (*i)[3].matched)
            return MusicalKey::parse (juce::String (i->str (1) + i->str (2) + i->str (3)));

    return {};
}

std::optional<double> tempoIn (const juce::StringArray& words, bool mayBeBare)
{
    const auto numberAt = [&] (int i) -> std::optional<double>
    {
        if (i < 0 || i >= words.size() || ! words[i].containsOnly ("0123456789")) return {};
        const int n = words[i].getIntValue();
        return n >= 40 && n <= 260 ? std::optional<double> (n) : std::nullopt;
    };

    for (int i = 0; i < words.size(); ++i)
        if (words[i] == "bpm")
        {
            if (const auto n = numberAt (i - 1)) return n;
            if (const auto n = numberAt (i + 1)) return n;
        }

    // "chop_Fm_142": packs leave out the unit, but numbers below 60 usually just count.
    if (mayBeBare)
        for (int i = 0; i < words.size(); ++i)
            if (const auto n = numberAt (i); n && *n >= 60 && *n <= 200 && words[i][0] != '0') return n;

    return {};
}
}

const std::vector<SoundType>& soundTypes()
{
    static const std::vector<SoundType> types
    {
        { "kick", "Kicks" }, { "snare", "Snares" }, { "clap", "Claps" }, { "hat", "Hats" }, { "open hat", "Open hats" }, { "rim", "Rims" }, { "tom", "Toms" },
        { "cymbal", "Cymbals" }, { "perc", "Percussion" }, { "drums", "Drums" }, { "808", "808s" }, { "bass", "Bass" }, { "keys", "Keys" }, { "guitar", "Guitars" },
        { "strings", "Strings" }, { "brass", "Brass" }, { "wind", "Wind" }, { "pad", "Pads" }, { "lead", "Leads" }, { "pluck", "Plucks" }, { "bell", "Bells" },
        { "synth", "Synths" }, { "chords", "Chords" }, { "melody", "Melodies" }, { "vocal", "Vocals" }, { "fx", "Effects" }
    };
    return types;
}

SoundFacts factsFrom (const juce::String& path)
{
    const auto parts = juce::StringArray::fromTokens (path, "/\\", "");
    SoundFacts facts;
    facts.isLoop = std::any_of (parts.begin(), parts.end(), [] (auto& p) { const auto words = wordsOf (p); return words.contains ("loop") || words.contains ("loops"); });

    for (int i = parts.size(); --i >= 0;)
    {
        const auto words = wordsOf (parts[i]);
        if (facts.type.empty()) facts.type = typeIn (words);
        if (! facts.key) facts.key = keyIn (parts[i].toStdString());
        if (! facts.tempo) facts.tempo = tempoIn (words, i == parts.size() - 1 && (facts.key || facts.isLoop));
    }

    if (facts.tempo) facts.isLoop = true;
    return facts;
}
}
