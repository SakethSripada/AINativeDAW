#pragma once

#include "model/Project.h"

/** What playback goes around: the song, some bars, or one clip. It is saved with the project, but
    isn't part of the song, so undo doesn't touch it. Message thread only. */
namespace daw
{
enum class LoopMode { song, range, clip };
}

namespace daw::songloop
{
using notation::Ticks;

struct Range
{
    Ticks start = 0, end = 0;
    bool operator== (const Range&) const = default;
};

struct Settings
{
    bool isOn = true;
    LoopMode mode = LoopMode::song;
    Range range;                            // set by hand; kept while another mode is chosen
    int clip = 0;                           // for LoopMode::clip
    Ticks at = 0;                           // a place in the song, for which pass of the clip's notes
};

/** An older project has only the engine's range, on or off. It is taken over as it is. */
Settings read (const Project&);
void write (const Project&, const Settings&);

/** Where the bar of the last clip's end is over, or 0 without clips. */
Ticks songEnd (const Project&);

/** What is really gone around: the song, if the bars or the clip that were chosen are gone. */
LoopMode modeOf (const Project&, const Settings&);

/** The part of the song to go around. Always some bars: without clips, or if the looped clip is
    gone, it is the whole song, and an empty song has eight. */
Range rangeOf (const Project&, const Settings&);

/** "song", "off", "3..5" for bars, or "c14". */
std::string describe (const Project&);
}
