#pragma once

#include "audio/FileAnalysis.h"
#include "commands/Registry.h"
#include "model/AudioClips.h"

/** Bringing recordings into the time and the key of the song. */
namespace daw::commands
{
struct AudioFit
{
    static constexpr std::string_view id = "audio.fit";
    static constexpr std::string_view doc = "Bring audio clips to the song's tempo and key: finds their beats, first bar, key and tuning, and starts them on a bar. "
                                            "Without a song.key only the tempo changes.";
    static constexpr std::string_view example = "t = track.add('Loop'); c = audio.add(t, '/samples/song.wav', at=1); audio.fit(c)";

    struct Args { std::vector<ClipRef> clips; std::optional<bool> key; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("clips", &Args::clips, "Clips to change"),
        arg ("key",   &Args::key,   "Off leaves the pitch alone")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct AudioLead
{
    static constexpr std::string_view id = "audio.lead";
    static constexpr std::string_view doc = "Give the song the tempo and key of an audio clip, and start the clip on a bar. For a remix: put the song in first and let it lead.";
    static constexpr std::string_view example = "t = track.add('Song'); c = audio.add(t, '/samples/song.wav', at=1); audio.lead(c)";

    struct Args { ClipRef clip; };
    using Out = Ok;

    static constexpr auto args = std::tuple { arg ("clip", &Args::clip, "Audio clip with a beat") };

    static Result<Out> run (Transaction&, const Args&);
};

/** How a file should be read at a place in the song to be in time and in key there. A tempo or key in
    the name of a file counts for more than what it sounds like. */
struct Fit
{
    audioclips::Reading reading;
    std::string summary;                                // what was found and done
    bool isFound = false;                               // it has a beat or a key
};

/** 2 counts a tempo twice as fast, 0.5 half as fast: whichever needs the least stretching to the song's. */
double levelFor (double tempo, double song);

Result<Fit> fitTo (const Project&, const juce::File&, notation::Ticks at, bool withKey, audioclips::Reading current = {});

/** The same reading with the beats that are found in the file, starting on one of them, for a clip whose
    tempo nobody has said. Unchanged if none are found. */
audioclips::Reading withFoundBeats (const Project&, const te::WaveAudioClip&, audioclips::Reading);

/** "97.3bpm steady, bar 1 at 0.41s, F#m, 12 cents flat". */
Result<std::string> describeAnalysis (const Project&, Ref clip);

void addWarpCommands (Registry&);
}
