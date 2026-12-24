#include "MusicalKey.h"

namespace daw
{
namespace
{
constexpr const char* sharps[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
constexpr const char* flats[]  { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };

/** As musicians write it, for reading. Files and commands keep the plain letters. */
juce::String withSigns (const char* name)
{
    return juce::String (name).replaceCharacter ('b', 0x266d).replaceCharacter ('#', 0x266f);
}
}

std::optional<MusicalKey> MusicalKey::parse (const juce::String& source)
{
    const auto text = source.trim();
    if (text.isEmpty()) return {};
    const int letter = juce::String ("C D EF G A B").indexOfChar (juce::CharacterFunctions::toUpperCase (text[0]));
    if (letter < 0 || text[0] == ' ') return {};

    MusicalKey key;
    int at = 1;
    int root = letter;
    if (text[at] == '#') { ++root; ++at; }
    else if (text[at] == 'b') { --root; ++at; }
    key.root = (root + 12) % 12;

    const auto rest = text.substring (at).trim();
    if (rest == "m" || rest.startsWithIgnoreCase ("min")) key.isMinor = true;
    else if (rest.isNotEmpty() && rest != "M" && ! rest.startsWithIgnoreCase ("maj")) return {};
    return key;
}

bool MusicalKey::prefersFlats() const
{
    const int major = isMinor ? (root + 3) % 12 : root;
    return major == 5 || major == 10 || major == 3 || major == 8 || major == 1;
}

juce::String MusicalKey::toText() const     { return juce::String (prefersFlats() ? flats[root] : sharps[root]) + (isMinor ? "m" : ""); }
juce::String MusicalKey::name() const       { return withSigns (prefersFlats() ? flats[root] : sharps[root]) + (isMinor ? " minor" : " major"); }
juce::String MusicalKey::shortName() const  { return withSigns (prefersFlats() ? flats[root] : sharps[root]) + (isMinor ? "m" : ""); }

juce::String pitchName (int pitch, const std::optional<MusicalKey>& key)
{
    const auto* names = key && key->prefersFlats() ? flats : sharps;
    return withSigns (names[pitch % 12]) + juce::String (pitch / 12 - 1);
}

std::vector<MusicalKey> allKeys()
{
    std::vector<MusicalKey> keys;
    for (int root = 0; root < 12; ++root)
        for (bool isMinor : { true, false }) keys.push_back ({ root, isMinor });
    return keys;
}

int semitonesToFit (MusicalKey from, MusicalKey to)
{
    const auto major = [] (MusicalKey k) { return k.isMinor ? (k.root + 3) % 12 : k.root; };
    return (major (to) - major (from) + 17) % 12 - 5;
}
}
