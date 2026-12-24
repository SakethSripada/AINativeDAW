#pragma once

#include "commands/Session.h"

/** What a recording made, before it is part of the project. */
namespace daw::recording
{
using notation::Ticks;

struct NoteTake
{
    int track = 0;
    Ticks start = 0, end = 0;                               // the part of the song that was recorded, or the loop
    std::vector<std::vector<notation::Note>> rounds;        // from the beginning of the song; one without a loop
    bool isLoop = false;
};

struct AudioTake
{
    struct Round { juce::File file; Ticks start = 0, end = 0; };

    int track = 0;
    std::vector<Round> rounds;                              // one without a loop
};

struct Takes
{
    std::vector<NoteTake> notes;
    std::vector<AudioTake> audio;
    bool keepsNotesApart = false;       // each round is a take of its own, rather than added to what was there

    bool empty() const          { return notes.empty() && audio.empty(); }
};

/** Adds the takes to the project and returns their clips.

    Notes go into the clip that was playing on the track if it covers all of what was recorded,
    so that a beat can be built up in passes. Otherwise they get a new pattern of whole bars.

    Sound never takes the place of sound. A recording gets a new clip, and what it lies over becomes
    a take of that clip (see model/ClipTakes.h). Clips that reach further are cut, so that the rest
    of them goes on playing. */
Result<std::vector<Ref>> add (commands::Transaction&, const Takes&);
}
