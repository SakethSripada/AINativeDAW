#pragma once

#include "dsp/stretch/Stretch.h"
#include "model/FileBeats.h"
#include "model/Project.h"

/** Clips that play a part of an audio file.

    The engine measures how far into a file a clip starts in time on the timeline, which
    changes with the clip's speed and the song's tempo. Here it is always time in the file.
    Which part of the file is heard when is worked out in one place, Timing, because the tempo
    of the song and that of the file can both change on the way.

    Message thread only. Changes go through the project's undo manager. */
namespace daw::audioclips
{
using notation::Ticks;

constexpr double shortestLoop = 0.02;           // seconds; less is a buzz rather than a loop

/** How a clip reads its file. */
struct Reading
{
    double offset = 0;                  // seconds into the file, or into the reversed file
    double fileTempo = 120;             // beats per minute; the average if there are markers
    bool isTempoAssumed = false;        // nobody has said or found it, so it is what the song had
    std::vector<FileBeats::Marker> markers {};      // where its beats are, if that isn't just from its start
    bool followsTempo = false;          // stretches the file from its own tempo to the song's
    double speed = 1;                   // when it doesn't follow
    bool keepsPitch = true;             // when the speed changes; off sounds like a turntable
    double pitch = 0;                   // semitones
    bool loops = false;                 // starts again at the end of the file, or of the part that loops
    double loopFrom = 0, loopTo = 0;    // seconds in the file as it is; 0 at the end for all of it
    bool reversed = false;

    FileBeats beats() const             { return FileBeats { fileTempo, markers }; }
};

/** Which part of the file plays at which time of the song, for a clip that starts somewhere. */
class Timing
{
public:
    Timing (const te::Edit&, Ticks clipStart, const Reading&, double fileSeconds);

    /** Seconds in the file, or in the reversed file. A loop goes round. */
    double secondsAt (Ticks) const;

    /** When a place in the file is reached that lies after the clip's offset. */
    double ticksAt (double seconds) const;

    /** The way through the file between two times, as straight lines. */
    struct Line { Ticks at = 0; double seconds = 0, perTick = 0; };
    std::vector<Line> lines (Ticks from, Ticks end) const;

    /** The whole file laid out along the song as if it neither started late nor looped. It can begin before
        the song does. */
    std::vector<Line> wholeFile() const;

private:
    // The file is measured in what passes evenly: its beats when it follows, or else seconds.
    double measure (double seconds) const;
    double secondsOf (double measured) const;
    double wrapped (double measured) const;
    double measuredAt (double songBeats) const;
    static std::vector<Line> linesBetween (std::vector<double> songBeats, const std::function<double (double songBeats)>& secondsAt);

    const te::Edit& edit;
    const Reading reading;
    const FileBeats beats;              // turned around if the clip is
    const double total;
    double startBeats = 0, startSeconds = 0, offset = 0, loopStart = 0, loopLength = 0;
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

/** How long a clip is that plays the rest of its file, or one round of its loop. */
Ticks lengthOf (const te::Edit&, Ticks start, const Reading&, double fileSeconds);

/** The clip gets a new ref. Without a length it is as long as the rest of the file. */
te::WaveAudioClip* add (Project&, te::AudioTrack&, const juce::File&, const juce::String& name, Ticks start, std::optional<Ticks> length, const Reading&);

Reading readingOf (const te::WaveAudioClip&);
Timing timingOf (const te::WaveAudioClip&);

/** What a clip plays, apart from where in the song it is. */
struct Place
{
    Ticks length = 0;
    Reading reading;
    double lastSecond = 0;              // in the file, where it ends
    bool keepsSeconds = false;          // it plays the same sound at any tempo, so its length in beats depends on it
};

Place placeOf (const te::WaveAudioClip&);

/** Puts what was there at this time, which can have another tempo. */
void put (te::WaveAudioClip&, Ticks start, const Place&);

/** Moves the edges and keeps the sound where it is. */
void trim (Project&, te::WaveAudioClip&, Ticks start, Ticks end);

/** Changes how the file is read. A clip that doesn't loop keeps the part of the file it plays,
    so its length changes with the speed. */
void setReading (Project&, te::WaveAudioClip&, const Reading&);

/** Turns the part that is heard around, rather than playing another part of the file. */
void setReversed (Project&, te::WaveAudioClip&, bool);

void setFile (Project&, te::WaveAudioClip&, const juce::File&);

/** The first and the last second of the file that the clip plays, or goes around, as the clip reads it. */
std::pair<double, double> partPlayed (const te::WaveAudioClip&);

/** The part that a clip which plays its file once would go around if it became a loop: what it plays now, and of a
    file that follows the tempo whole bars of so many beats, if it has any. Zeros for the whole file. */
std::pair<double, double> partToLoop (const te::WaveAudioClip&, double beatsPerBar);

/** Seconds of fade that an edge needs so that it doesn't click: one in the middle of a sound, unless the clip
    beside it goes on there. */
std::pair<double, double> edgeFades (const te::WaveAudioClip&);

/** Another file that is a piece of the one it has, between two times of it. It sounds the same. */
void setPiece (Project&, te::WaveAudioClip&, const juce::File&, double from, double to);

/** How the clip is to be stretched, or nothing to go by what its file sounds like. */
std::optional<dsp::Material> materialOf (const te::WaveAudioClip&);
void setMaterial (Project&, te::WaveAudioClip&, std::optional<dsp::Material>);

/** The part that repeats, in the file as the clip reads it. */
std::pair<double, double> loopOf (const Reading&, double fileSeconds);

/** The tempos in the clip's file for the engine, or nothing if the same one goes for all of it. */
std::vector<te::tempo::TempoChange> temposOf (const te::WaveAudioClip&);

/** Where a clip may begin and end so that there is always something to play. */
std::pair<Ticks, Ticks> limitsOf (const te::WaveAudioClip&);
}
