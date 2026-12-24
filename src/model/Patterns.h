#pragma once

#include "model/Project.h"
#include "notation/Notes.h"

/** Patterns and the clips that place them on the timeline.

    A pattern belongs to a track, or to a group, in which case it holds a lane of notes
    for each track inside. Every note clip is a placement of a pattern: one empty
    Tracktion clip per lane, all with the same ref, which look the notes up when playback
    is built. Editing a pattern therefore changes every clip that uses it.

    Message thread only. Changes go through the project's undo manager. */
namespace daw::patterns
{
using notation::Ticks;

juce::ValueTree create (Project&, te::Track& owner, const juce::String& name, Ticks length);
juce::ValueTree find (const Project&, int number);
std::vector<juce::ValueTree> all (const Project&);
te::Track* ownerOf (const Project&, const juce::ValueTree& pattern);
void setLength (Project&, juce::ValueTree pattern, Ticks);

/** Makes the pattern longer by filling the new part with what was there, so that a clip that repeats it
    goes on sounding the same. Notes that were past the end, and didn't play, are dropped. */
void repeatTo (Project&, juce::ValueTree pattern, Ticks length);

/** Lets another track play the pattern of one track. Its clips have to be moved there too. */
void setOwner (Project&, juce::ValueTree pattern, te::AudioTrack&);

/** Lets a group have the pattern of one of its tracks, which goes on playing what it did. */
void giveToGroup (Project&, juce::ValueTree pattern, te::Track& group);

/** Copies the pattern's notes and settings under a new ref. */
juce::ValueTree duplicate (Project&, const juce::ValueTree& pattern);

/** Deletes the pattern and every clip that uses it. */
void remove (Project&, juce::ValueTree pattern);

//==============================================================================
/** Notes keyed by the number of the track they play on. */
notation::ChannelNotes notesIn (const Project&, const juce::ValueTree& pattern);

/** Makes a track's notes exactly these, leaving nodes for unchanged notes alone. */
void setNotes (Project&, juce::ValueTree pattern, int trackNumber, const std::vector<notation::Note>&);

/** The lane names and pitches that the notation of this pattern uses. */
std::vector<notation::Lane> lanesOf (const Project&, const juce::ValueTree& pattern);

//==============================================================================
struct Placement
{
    int number = 0;
    juce::ValueTree pattern;
    std::vector<te::MidiClip*> clips;       // one for each lane, never empty
    Ticks start = 0, length = 0;
    Ticks offset = 0;                       // how far into the pattern it begins
    bool mute = false;
};

/** Returns the new clip's ref, or nothing if the pattern has no tracks to play on. */
std::optional<Ref> place (Project&, const juce::ValueTree& pattern, Ticks start, Ticks length, Ticks offset = 0);
std::optional<Placement> findPlacement (const Project&, int number);

/** Looks up many clips in one pass. The result is in the order asked for, and a clip that
    doesn't exist has no te clips. */
std::vector<Placement> findPlacements (const Project&, const std::vector<int>& numbers);

/** All clips in the project, or those of one pattern, in timeline order. */
std::vector<Placement> placements (const Project&, int patternNumber = 0);

/** Where a pattern plays first, or the start of the song if it isn't in it. */
Ticks firstUse (const Project&, const juce::ValueTree& pattern);

/** How long a bar is where the pattern plays first, which is how its notes are written. */
Ticks ticksPerBar (const Project&, const juce::ValueTree& pattern);

void setPosition (Project&, const Placement&, Ticks start, Ticks length, Ticks offset);
void setMute (Project&, const Placement&, bool);
void removePlacement (Project&, const Placement&);

/** Notes with a chance fall in this clip as they do in the other, of which it was a part. */
void sharesChances (Project&, const Placement&, const Placement& other);

/** Points the clip at another pattern of the same track or group. */
void setPattern (Project&, const Placement&, const juce::ValueTree& pattern);

//==============================================================================
bool isPlacement (const te::MidiClip&);

/** Builds the event list for one clip, in beats from the start of its pattern. */
juce::MidiMessageSequence createPlaybackSequence (const te::MidiClip&);

struct SongNote
{
    Ticks start = 0, end = 0;
    int pitch = 60, velocity = 100;
};

/** The notes that play on a track, over the whole song and in order. Slides aren't notes. */
std::vector<SongNote> notesOn (const te::AudioTrack&);

/** The same as they are written, before swing and grooves. */
std::vector<SongNote> writtenNotesOn (const te::AudioTrack&);

/** When notes start on a track, over the whole song and in order. */
std::vector<Ticks> hitsOn (const te::AudioTrack&);

/** When the track that chokes this one cuts it off, as a closed hi-hat does an open one. */
std::vector<Ticks> chokesOn (const te::AudioTrack&);
}
