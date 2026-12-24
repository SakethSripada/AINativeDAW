#pragma once

#include "commands/Registry.h"

/** Turning what tracks and clips play into audio. The files go beside the project and are never replaced;
    undo takes back what was done with them. */
namespace daw::commands
{
struct ClipBounce
{
    static constexpr std::string_view id = "clip.bounce";
    static constexpr std::string_view doc = "Turn clips into audio with the instrument and effects of their track, on a new track below it that has the same fader. The clips stay, muted. "
                                            "effects=off makes audio clips into new files where they are, with their stretching, fades and gain in them.";
    static constexpr std::string_view example = "k = track.add('Kick'); device.add(k, 'drum'); c = clip.add(k, at=1, notes='1 3'); a = clip.bounce(c)";

    struct Args { std::vector<ClipRef> clips; std::optional<bool> effects; };
    using Out = ClipRef;

    static constexpr auto args = std::tuple {
        arg ("clips",   &Args::clips,   "Clips to turn into audio; those on one track become one clip"),
        arg ("effects", &Args::effects, "Off leaves out the devices of the track, for audio clips only")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct TrackRender
{
    static constexpr std::string_view id = "track.render";
    static constexpr std::string_view doc = "Record tracks together as they are heard, with their faders and groups, into one clip on a new track. The tracks stay as they are.";
    static constexpr std::string_view example = "k = track.add('Kick'); device.add(k, 'drum'); clip.add(k, at=1, len=4bar, notes='1 3'); a = track.render(k, bars=1..3)";

    struct Args { std::vector<TrackRef> tracks; std::optional<BarRange> bars; std::optional<std::string> name; };
    using Out = ClipRef;

    static constexpr auto args = std::tuple {
        arg ("tracks", &Args::tracks, "Tracks and groups to hear"),
        arg ("bars",   &Args::bars,   "Part of the song, 5..9 for bars 5 to 8; otherwise from their first clip until the last has rung out"),
        arg ("name",   &Args::name,   "Name of the new track")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct AudioSplit
{
    static constexpr std::string_view id = "audio.split";
    static constexpr std::string_view doc = "Split what an audio clip plays into two tracks. hits: drums and other short sounds apart from tones. center: what is in the middle of the stereo picture, often the voice, "
                                            "the bass and the kick, apart from the sides. Neither takes single instruments out cleanly. The clip stays, muted.";
    static constexpr std::string_view example = "t = track.add('Song'); c = audio.add(t, '/samples/song.wav', at=1); audio.split(c, into=hits)";

    struct Args { ClipRef clip; std::string into; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("clip", &Args::clip, "Audio clip"),
        arg ("into", &Args::into, "hits or center")
    };

    static Result<Out> run (Transaction&, const Args&);
};

void addRenderCommands (Registry&);
}
