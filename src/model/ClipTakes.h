#pragma once

#include "model/Clips.h"

/** Several recordings of one place in the song, of which one plays.

    Tracktion's clips know takes too, but only as other files for the same clip: all of them would
    have to begin at the same moment, be as long, and be read in the same way. People start and
    stop where they like. So the takes are kept here. A clip is the window, and each take is a
    recording lined up with the song behind it, with its own start, length and settings. Choosing
    one shows as much of it as fits in the window. Trimming or cutting the clip changes the window
    and never a take.

    The takes of a note clip are patterns.

    Message thread only. Changes go through the project's undo manager. */
namespace daw::takes
{
using notation::Ticks;

/** Which of its takes a clip plays, from 1. A clip without others has one. */
struct Choice
{
    int chosen = 1, count = 1;
    auto operator<=> (const Choice&) const = default;
};

Choice choiceOf (const Project&, const clips::Clip&);

/** The place in the song that the takes share. The clip fills less of it while a take plays that is shorter. */
struct Window
{
    Ticks start = 0, end = 0;
    auto operator<=> (const Window&) const = default;
};

Window windowOf (const clips::Clip&);

/** The clip keeps its ref, its name and whether it is muted. An audio clip's object is replaced. */
Status choose (Project&, const clips::Clip&, int take);

//==============================================================================
/** A recording lined up with the song. */
struct Take
{
    juce::ValueTree clip;               // its settings, as a clip without takes has them
    Ticks start = 0;
    audioclips::Place place;
    double seconds = 0;                 // the length of the file

    Ticks end() const                   { return start + place.length; }
};

/** Every take of an audio clip, whole, in order. */
std::vector<Take> all (const te::WaveAudioClip&);

/** Makes these the clip's takes, with the one that it plays among them. */
void set (Project&, te::WaveAudioClip&, const std::vector<Take>&, int chosen);

/** Whether both play the same sound at the same time, where both do. Then one of them is enough. */
bool isSameRecording (const te::Edit&, const Take&, const Take&);

/** The files of all takes, in order. */
std::vector<juce::File> filesOf (const te::WaveAudioClip&);
void setFile (Project&, te::WaveAudioClip&, int take, const juce::File&);

//==============================================================================
/** To be told after an audio clip was trimmed from the start it had before. */
void windowTrimmed (Project&, te::WaveAudioClip&, Ticks startBefore);

/** Keeps takes in line with their clip while the tempo under it changes, because the song's does or
    because the clip goes elsewhere: ask before, tell after. */
struct Alignment
{
    std::vector<double> atClipStart;                // the second of each take that is heard there
    double secondsBefore = 0, secondsAfter = 0;     // of the place that the takes share
};
Alignment alignmentOf (const te::WaveAudioClip&);
void realign (Project&, te::WaveAudioClip&, const Alignment&);

//==============================================================================
/** The patterns of a note clip, in order. Those that were deleted are left out. */
std::vector<int> patternsOf (const Project&, const clips::Clip&);
void setPatterns (Project&, const clips::Clip&, const std::vector<int>&);
}
