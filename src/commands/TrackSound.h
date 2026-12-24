#pragma once

#include "commands/Transaction.h"
#include <string_view>

/** What a track plays, and what kind of track that makes it. Everything that treats drums, melodies and recordings
    differently asks here: which editor opens, the icon, where something may be dropped. */
namespace daw::commands
{
struct TrackSound
{
    std::string id;                     // as the catalog has it, "wavetable/Glass Bell"; empty for a file of one's own
    std::string name;                   // "Glass Bell"
    std::string kind, second;           // "keys", "bell". See library/SoundKinds.h. Empty for a sample whose name doesn't say it
};

enum class TrackKind
{
    drums,                              // a drum, a kit, or a group of drums that share their clips
    melodic,
    audio,                              // recordings or loops
    group,
    returns,                            // what others send to
    empty
};

/** "drums", as read() shows it. */
std::string_view nameOf (TrackKind);

/** The sound of the track's first instrument. Nothing without one. */
std::optional<TrackSound> soundOf (const Project&, const te::Track&);

/** The same for one instrument. */
TrackSound soundOf (const Project&, te::Plugin& instrument);

/** Where the notes of a track are, in all patterns that it has any in. */
enum class Hits { none, onRoot, elsewhere };
Hits hitsOf (const Project&, const te::Track&);

/** Never goes by the names of tracks. */
TrackKind kindOf (const Project&, const te::Track&);

/** Notes on an instrument what it plays from now on. */
void rememberSound (Transaction&, te::Plugin& instrument, const TrackSound&);

/** The same after a sample, a file or a recording was put into the instrument, whatever preset it had. */
void rememberWhatPlays (Transaction&, te::Plugin& instrument);
}
