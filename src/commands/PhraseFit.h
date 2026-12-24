#pragma once

#include "commands/PresetSound.h"
#include "model/MusicalKey.h"
#include "model/Project.h"

/** Phrases that show a sound the way it would be in the song. */
namespace daw::commands
{
struct PhraseFit
{
    std::optional<MusicalKey> key;                      // of the song, or the one its notes fit best
    std::optional<int> root;                            // too few notes for a key: only this one, 0 to 11, and its fifth
    double tempo = 120;
    juce::String likeWhat;                              // the track that the key was taken from, if the song has none

    /** Different whenever the phrase would be. */
    std::string toText() const;
};

/** The song's key and tempo at this time. Without a key it goes by the notes of the melodic tracks. */
PhraseFit fitFor (const Project&, notation::Ticks at);

/** The phrase that shows a preset, in this key and tempo. Drums keep their keys, and effects their sound. */
Phrase phraseFor (const presets::Preset&, const PhraseFit&);

/** Such a phrase as text for clip.add. */
std::string textOf (const Phrase&, const PhraseFit&, notation::Ticks bar);
}
