#pragma once

#include "model/MusicalKey.h"
#include <string>
#include <vector>

namespace daw::commands
{
/** What a song or loop is like that goes into a mix with others. */
struct MashupPart
{
    double tempo = 0;                                   // 0 without a beat
    std::optional<MusicalKey> key;
};

struct MashupPlan
{
    double tempo = 0;                                   // 0 if none of them has a beat
    std::optional<MusicalKey> key;

    struct Change
    {
        double speed = 1;                               // how much faster it plays
        int semitones = 0;
    };

    std::vector<Change> changes;                        // one for each part
};

/** Finds the tempo and the key that change the parts least, all of them together. A song may count twice as
    fast or half as fast as another, and keys with the same notes, such as A minor and C major, fit as they
    are. A tempo or key that is given stays. */
MashupPlan planMashup (const std::vector<MashupPart>&, std::optional<double> tempo = {}, std::optional<MusicalKey> key = {});
}
