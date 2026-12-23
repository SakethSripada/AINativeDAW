#pragma once

#include "model/Project.h"

/** Clips that play a part of an audio file.

    The engine measures how far into a file a clip starts in time on the timeline, which
    changes with the clip's speed and the song's tempo. Here it is always time in the file.

    Message thread only. Changes go through the project's undo manager. */
namespace daw::audioclips
{
using notation::Ticks;

/** How a clip reads its file. */
struct Reading
{
    double offset = 0;                  // seconds into the file, or into the reversed file
    double fileTempo = 120;             // beats per minute
    bool followsTempo = false;          // stretches the file from its own tempo to the song's
    double speed = 1;                   // when it doesn't follow
    bool keepsPitch = true;             // when the speed changes; off sounds like a turntable
    double pitch = 0;                   // semitones
    bool loops = false;                 // starts again at the end of the file
    bool reversed = false;

    /** Seconds of the file that pass in one beat of the song. */
    double secondsPerBeat (double songTempo) const      { return followsTempo ? 60.0 / fileTempo : speed * 60.0 / songTempo; }
};

/** What is known about a file before it is used. */
struct FileInfo
{
    double seconds = 0;
    std::optional<double> tempo;        // from its name or what it says about itself
};

Result<FileInfo> examine (te::Engine&, const juce::File&);

std::vector<te::WaveAudioClip*> all (const Project&);
bool isMissing (const te::WaveAudioClip&);
juce::File fileOf (const te::WaveAudioClip&);

/** The length of the file in seconds, or 0 if it can't be read. */
double fileSeconds (const te::WaveAudioClip&);

/** The clip gets a new ref. Without a length it is as long as the rest of the file. */
te::WaveAudioClip* add (Project&, te::AudioTrack&, const juce::File&, const juce::String& name, Ticks start, std::optional<Ticks> length, const Reading&);

Reading readingOf (const te::WaveAudioClip&);

/** Changes how the file is read. A clip that doesn't loop keeps the part of the file it plays,
    so its length changes with the speed. */
void setReading (Project&, te::WaveAudioClip&, const Reading&);

/** Turns the part that is heard around, rather than playing another part of the file. */
void setReversed (Project&, te::WaveAudioClip&, bool);

void setFile (Project&, te::WaveAudioClip&, const juce::File&);

/** Where a clip may begin and end so that there is always something to play. */
std::pair<Ticks, Ticks> limitsOf (const te::WaveAudioClip&);
}
