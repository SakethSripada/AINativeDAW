#pragma once

#include "commands/Registry.h"

/** Turning recordings into something to play: slices on keys, and samples in tune. */
namespace daw::commands
{
struct AudioChop
{
    static constexpr std::string_view id = "audio.chop";
    static constexpr std::string_view doc = "Cut an audio clip into slices on a new track, each on its own key, with a pattern that plays them as before. "
                                            "The clip stays, muted. Move, repeat or leave out notes to make something new.";
    static constexpr std::string_view example = "t = track.add('Loop'); c = audio.add(t, '/samples/song.wav', at=1); n = audio.chop(c, by='1/4')";

    struct Args { ClipRef clip; std::optional<std::string> by; };
    using Out = ClipRef;

    static constexpr auto args = std::tuple {
        arg ("clip", &Args::clip, "Audio clip"),
        arg ("by",   &Args::by,   "hits, or a note length from the clip's start: 1/1, 1/2, 1/4, 1/8, 1/16 or 1/32. 1/4 is a quarter note here, one beat")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct SamplerFindRoot
{
    static constexpr std::string_view id = "sampler.findRoot";
    static constexpr std::string_view doc = "Set a sampler's root and tune to the pitch its sample has, so that it plays in tune with everything else.";
    static constexpr std::string_view example = "t = track.add('Keys'); d = device.add(t, 'sampler'); d.sample = '/samples/tone.wav'; sampler.findRoot(d)";

    struct Args { DeviceRef device; };
    using Out = Ok;

    static constexpr auto args = std::tuple { arg ("device", &Args::device, "Sampler with a sample") };

    static Result<Out> run (Transaction&, const Args&);
};

void addChopCommands (Registry&);
}
