#pragma once

#include <juce_core/juce_core.h>
#include <optional>

namespace daw
{
/** A key such as "F#m", which marks the rows of the note grid. Major and natural minor. */
struct MusicalKey
{
    int root = 0;               // 0 is C
    bool isMinor = false;

    static std::optional<MusicalKey> parse (const juce::String&);

    bool contains (int pitch) const
    {
        constexpr int major = 0b101010110101, minor = 0b010110101101;      // semitones above the root, lowest bit first
        return (((isMinor ? minor : major) >> ((pitch - root + 1200) % 12)) & 1) != 0;
    }

    juce::String toText() const;            // as the project stores it: "F#m"
    juce::String name() const;              // the same for reading, with real flat and sharp signs
    juce::String shortName() const;         // "F♯m", where there is little room
    bool prefersFlats() const;
};

/** The shortest way from one key to another, in semitones. A minor key fits where its relative major does. */
int semitonesToFit (MusicalKey from, MusicalKey to);

/** "C4" for 60, with the flats or sharps that suit the key. */
juce::String pitchName (int pitch, const std::optional<MusicalKey>& = {});

/** All 24 keys, minor and major side by side from C upwards. */
std::vector<MusicalKey> allKeys();
}
