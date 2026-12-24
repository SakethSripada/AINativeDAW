#pragma once

#include "model/AudioClips.h"
#include "model/Patterns.h"

/** What clips have in common, whether they hold notes or audio.

    Message thread only. Changes go through the project's undo manager. */
namespace daw::clips
{
using notation::Ticks;

struct Clip
{
    int number = 0;                             // 0 if there is no such clip
    Ticks start = 0, length = 0;
    bool mute = false;

    patterns::Placement notes;                  // of a note clip
    te::WaveAudioClip* audio = nullptr;         // of an audio clip

    Ticks end() const       { return start + length; }
};

/** Clips that overlap by less than this only touch. The end of an audio clip rarely falls on a whole tick. */
inline constexpr Ticks touching = notation::ticksPerBeat / 64;

/** The track or group that it plays on, or 0. */
int ownerOf (const Project&, const Clip&);

/** In timeline order. */
std::vector<Clip> all (const Project&);

Clip find (const Project&, int number);

/** In the order asked for. */
std::vector<Clip> find (const Project&, const std::vector<int>& numbers);

/** The numbers of the clips that play at the same time as one of these and on a track of one of them. */
std::vector<int> playingWith (const Project&, const std::vector<Clip>&);

std::string nameOf (const Clip&);

void move (Project&, const Clip&, Ticks start);

/** Moves the edges while the content stays where it is in the song. An audio clip that doesn't
    loop stops where its file does. */
void trim (Project&, const Clip&, Ticks start, Ticks end);

/** Nothing if the clip can't be placed. */
std::optional<Ref> copy (Project&, const Clip&, Ticks start);

/** To another track, where it is a clip like any other also if the track it comes from is frozen. The engine
    may make a new object for it. */
void moveToTrack (Project&, te::WaveAudioClip&, te::AudioTrack&);

void setMute (Project&, const Clip&, bool);
void remove (Project&, const Clip&);
}
