#pragma once

#include "dsp/core/MusicalScale.h"
#include <array>
#include <juce_core/juce_core.h>
#include <optional>

namespace daw
{
/** A key such as "F#m" or "D dorian", which marks the rows of the note grid. The scales are those that
    the devices use too; see dsp::musicalScales. */
struct MusicalKey
{
    int root = 0;               // 0 is C
    bool isMinor = false;       // its third is minor
    const dsp::MusicalScale* otherScale = nullptr;      // when it is neither major nor natural minor

    static std::optional<MusicalKey> parse (const juce::String&);

    const dsp::MusicalScale& scale() const;
    bool contains (int pitch) const         { return scale().contains (pitch, root); }

    juce::String toText() const;            // as the project stores it: "F#m"
    juce::String name() const;              // the same for reading, with real flat and sharp signs
    juce::String shortName() const;         // "F♯m", where there is little room
    bool prefersFlats() const;
};

/** The shortest way from one key to another, in semitones. Keys with the same notes, such as
    A minor, C major and D dorian, fit as they are. */
int semitonesToFit (MusicalKey from, MusicalKey to);

/** The major or minor key that notes fit best, by how much there is of each of the twelve: the one that has them
    all, or else most of them, and whose own notes stand out. Nothing without at least three different ones. */
std::optional<MusicalKey> bestKey (const std::array<double, 12>& amounts);

/** How far the notes of a chord are from a pitch. `chord` is a name such as "m7". In a key, the chord is
    built from its notes, and the name only says how many there are. */
std::vector<int> chordIntervals (int pitch, const dsp::ChordShape& chord, const std::optional<MusicalKey>& = {});

/** "C4" for 60, with the flats or sharps that suit the key. */
juce::String pitchName (int pitch, const std::optional<MusicalKey>& = {});

/** All 24 keys, minor and major side by side from C upward. */
std::vector<MusicalKey> allKeys();
}
