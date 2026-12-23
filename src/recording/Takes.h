#pragma once

#include "commands/Session.h"

/** What a recording made, before it is part of the project. */
namespace daw::recording
{
using notation::Ticks;

struct NoteTake
{
    int track = 0;
    Ticks start = 0, end = 0;                   // the part of the song that was recorded, or the loop
    std::vector<notation::Note> notes;          // from the beginning of the song
    bool isLoop = false;
};

struct AudioTake
{
    int track = 0;
    Ticks start = 0, length = 0;
    std::vector<juce::File> files;              // one for each time around the loop
};

struct Takes
{
    std::vector<NoteTake> notes;
    std::vector<AudioTake> audio;

    bool empty() const          { return notes.empty() && audio.empty(); }
};

/** Adds the takes to the project and returns their clips.

    Notes go into the clip that was playing on the track if it covers all of what was recorded,
    so that a beat can be built up in passes. Otherwise they get a new pattern of whole bars.
    Audio always gets a new clip, which plays the last time around the loop. */
Result<std::vector<Ref>> add (commands::Transaction&, const Takes&);
}
