#pragma once

#include "model/Project.h"
#include <map>
#include <set>

namespace daw::commands
{
/** A fader at this many decibels or fewer is down. */
inline constexpr double inaudible = -60.0;

/** Whether a fader is down for good: nothing that was drawn and no modulator can bring it up. */
bool isDown (const te::VolumeAndPanPlugin&);

/** Why a track that has something to play can't be heard, the first cause in this order. */
struct Silence
{
    enum class Cause { none, noInstrument, pluginMissing, muted, otherSoloed, levelDown };

    Cause cause = Cause::none;
    int by = 0;                         // the muted group, or the first track that is soloed

    bool operator== (const Silence&) const = default;
};

/** What the clips play on a track. */
struct Content { bool notes = false, audio = false; };

/** By track. The clips of a group play on all of its lanes. */
std::map<int, Content> contentOf (const Project&);

/** The silent tracks of the project, and why. Those without a clip are new rather than broken,
    so they are left out, as are groups, which only pass sound on. */
std::map<int, Silence> silentTracks (const Project&, const std::map<int, Content>&);
inline std::map<int, Silence> silentTracks (const Project& p)       { return silentTracks (p, contentOf (p)); }

/** Whether each track is left out because another one is soloed. Soloing a group lets its tracks
    through, and soloing a track lets its group through. Empty while nothing is soloed. */
std::set<int> silencedBySolo (const Project&);

/** In a few words, such as "Bass is soloed". */
std::string describe (const Project&, const Silence&);
}
