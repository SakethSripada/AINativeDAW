#pragma once

#include "base/Result.h"
#include "notation/BarMap.h"
#include <juce_core/juce_core.h>
#include <string>
#include <vector>

/** Beats, bass lines, chords and melodies to start from. They come with the application as text files, one for
    each, in assets/patterns:

        kind = bass
        style = trap 808
        tempo = 140
        sound = Clean 808
        key = Cm
        chords = Cm Cm Ab Gm

        C2@1:1.5 C2@2.75:.5 | C2@1.5:1

    What follows the empty line are notes as scripts write them. Drums are written by the names that a kit has
    for them. Everything else is in the key that is given, and is moved to the key of the song when it is used. */
namespace daw::library
{
struct ReadyPattern
{
    std::string name, kind;                             // "drums", "bass", "chords" or "melody"
    std::string role;                                   // of drums: "basic", "variation" or "fill"
    std::string style;                                  // words to find it by
    std::string sound;                                  // what plays it on a track of its own
    std::string key, chords;                            // one chord for each bar
    std::string notes;
    notation::Meter meter;                              // 4/4 unless the file has a line for it, such as meter = 6/8
    double tempo = 120;                                 // it is meant for
    int swing = 0;                                      // percent
};

Result<ReadyPattern> parseReadyPattern (std::string name, const juce::String& text);

/** Beats first, then in the order of their names, with the three beats of a style in the order of their roles. */
const std::vector<ReadyPattern>& readyPatterns();

/** Those in which every word is found, at the start of one of theirs. */
std::vector<const ReadyPattern*> findReadyPatterns (std::string_view words, std::string_view kind = {});

/** By name. Otherwise the error names those that are close. */
Result<const ReadyPattern*> readyPattern (std::string_view name);
}
