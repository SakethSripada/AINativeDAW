#include "MusicalKey.h"
#include <algorithm>
#include <cmath>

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
    if (rest == "m" || rest.equalsIgnoreCase ("min") || rest.equalsIgnoreCase ("minor")) key.isMinor = true;
    else if (rest.isNotEmpty() && rest != "M" && ! rest.equalsIgnoreCase ("maj") && ! rest.equalsIgnoreCase ("major"))
    {
        const auto plain = [] (const juce::String& s) { return s.removeCharacters (" ").toLowerCase(); };
        const auto scales = dsp::musicalScales();
        const auto found = std::find_if (scales.begin(), scales.end(), [&] (auto& s) { return plain ({ s.id.data(), s.id.size() }) == plain (rest); });
        if (found == scales.end()) return {};
        key.otherScale = &*found;
        key.isMinor = found->contains (3, 0) && ! found->contains (4, 0);
    }

    return key;
}

const dsp::MusicalScale& MusicalKey::scale() const
{
    static const auto& major = *dsp::findScale ("major");
    static const auto& minor = *dsp::findScale ("minor");
    return otherScale != nullptr ? *otherScale : isMinor ? minor : major;
}

std::vector<int> chordIntervals (int pitch, const dsp::ChordShape& chord, const std::optional<MusicalKey>& key)
{
    // Only a scale of seven notes has a chord on each of them.
    const bool usesKey = key && key->scale().size() == 7;
    const int from = usesKey ? key->scale().nearest (pitch, key->root) : pitch;
    const auto shape = usesKey ? dsp::chordInScale (key->scale(), key->root, from, chord.size) : chord;

    std::vector<int> result;
    for (int interval : shape.notes()) result.push_back (from - pitch + interval);
    return result;
}

bool MusicalKey::prefersFlats() const
{
    const int major = isMinor ? (root + 3) % 12 : root;
    return major == 5 || major == 10 || major == 3 || major == 8 || major == 1;
}

juce::String MusicalKey::toText() const
{
    const juce::String rootName (prefersFlats() ? flats[root] : sharps[root]);
    if (otherScale != nullptr) return rootName + " " + juce::String (otherScale->id.data(), otherScale->id.size());
    return rootName + (isMinor ? "m" : "");
}

juce::String MusicalKey::name() const
{
    const auto& s = scale();
    return withSigns (prefersFlats() ? flats[root] : sharps[root]) + " " + juce::String (s.name.data(), s.name.size()).toLowerCase();
}

juce::String MusicalKey::shortName() const
{
    return otherScale != nullptr ? name() : withSigns (prefersFlats() ? flats[root] : sharps[root]) + (isMinor ? "m" : "");
}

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
    // The major key with the most notes in common, so that D dorian is C. If several share as many, as
    // with five notes, it is the one that major and minor would have.
    const auto major = [] (const MusicalKey& k)
    {
        const auto shared = [&] (int root) { int n = 0; for (int p = 0; p < 12; ++p) n += k.contains (p) && dsp::findScale ("major")->contains (p, root); return n; };
        int best = k.isMinor ? (k.root + 3) % 12 : k.root;
        if (k.otherScale != nullptr)
            for (int root = 0; root < 12; ++root) if (shared (root) > shared (best)) best = root;
        return best;
    };

    return (major (to) - major (from) + 17) % 12 - 5;
}

std::optional<MusicalKey> bestKey (const std::array<double, 12>& amounts)
{
    if (std::ranges::count_if (amounts, [] (double a) { return a > 0; }) < 3) return {};

    // How much listeners feel each step of a key to belong to it (Krumhansl and Kessler, 1982).
    constexpr double major[] { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    constexpr double minor[] { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    std::optional<MusicalKey> best;
    std::pair<double, double> bestScore;

    for (auto& key : allKeys())
    {
        const auto& profile = key.isMinor ? minor : major;
        double inside = 0, weight = 0, squares = 0;
        for (int step = 0; step < 12; ++step)
        {
            const double amount = amounts[(std::size_t) ((key.root + step) % 12)];
            if (key.contains (key.root + step)) inside += amount;
            weight += amount * profile[step];
            squares += profile[step] * profile[step];
        }

        const std::pair score { inside, weight / std::sqrt (squares) };
        if (! best || score.first > bestScore.first + 1.0e-9 || (score.first > bestScore.first - 1.0e-9 && score.second > bestScore.second))
        {
            best = key;
            bestScore = score;
        }
    }

    return best;
}
}
