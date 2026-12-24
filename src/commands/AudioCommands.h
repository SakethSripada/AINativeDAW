#pragma once

#include "commands/ClipEdits.h"
#include "commands/Registry.h"

namespace daw::commands
{
struct AudioAdd
{
    static constexpr std::string_view id = "audio.add";
    static constexpr std::string_view doc = "Put an audio file on a track. If its tempo is known, it follows the song's tempo and loops. fit=on works out the rest for a loop or a whole song.";
    static constexpr std::string_view example = "t = track.add('Loop'); c = audio.add(t, '/samples/break 120bpm.wav', at=1, len=8bar); c.gain = -3dB";

    struct Args { TrackRef track; std::string file; notation::Position at; std::optional<Beats> len; std::optional<double> tempo; std::optional<bool> fit; std::optional<std::string> over = {}; };
    using Out = ClipRef;

    static constexpr auto args = std::tuple {
        arg ("track", &Args::track, "Track that plays it"),
        arg ("file",  &Args::file,  "Whole path of the audio file"),
        arg ("at",    &Args::at,    "Start, bar[.beat]"),
        arg ("len",   &Args::len,   "Length; otherwise the whole file"),
        arg ("tempo", &Args::tempo, "The file's own tempo, if its name doesn't tell").range (20, 400, Unit::beatsPerMinute),
        arg ("fit",   &Args::fit,   "On finds its beats and key and brings it to the song's tempo and key"),
        arg ("over",  &Args::over,  overDoc)
    };

    static Result<Out> run (Transaction&, const Args&);
};

/** How long the clip will be that this adds, to show it before. Nothing for a file that can't be read, or whose beats
    aren't found yet: that takes a moment, and audio::analyzeSoon does it beforehand. */
std::optional<notation::Ticks> lengthWhenAdded (const Project&, const juce::File&, notation::Ticks at, std::optional<double> tempo, bool fit);

/** The properties that only audio clips have. */
const std::vector<PropertyInfo>& audioClipProperties();

/** Everything about an audio clip that differs from a new one, on one line. */
std::string describeAudioClip (const Project&, Ref);

/** Reads a path that a command or property was given and checks that the author may use the file. */
Result<juce::File> readFilePath (const Transaction&, const std::string& path);

void addAudioCommands (Registry&);
}
