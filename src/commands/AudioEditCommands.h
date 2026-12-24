#pragma once

#include "commands/Registry.h"

/** What the audio editor does to a clip besides setting its properties. */
namespace daw::commands
{
struct AudioPin
{
    static constexpr std::string_view id = "audio.pin";
    static constexpr std::string_view doc = "Say which beat of an audio clip a place in its file is on, and stretch what lies between it and the next pins to fit. "
                                            "The place moves to the attack nearest to it. clip.warp lists the pins.";
    static constexpr std::string_view example = "t = track.add('Loop'); c = audio.add(t, '/samples/break 120bpm.wav', at=1); audio.pin(c, at=0.52s, beat=2)";

    struct Args { ClipRef clip; double at; std::optional<double> beat; std::optional<bool> exact; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("clip",  &Args::clip,  "Audio clip"),
        arg ("at",    &Args::at,    "Place in the file").range (0, 36000, Unit::seconds),
        arg ("beat",  &Args::beat,  "Beat counted from 1 at the start of the first bar, 2.5 for halfway between two; the nearest whole one otherwise"),
        arg ("exact", &Args::exact, "On takes the place as it is, away from any attack")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct AudioUnpin
{
    static constexpr std::string_view id = "audio.unpin";
    static constexpr std::string_view doc = "Remove the pin nearest to a place in the file of an audio clip, or all of them. The file then keeps one tempo.";
    static constexpr std::string_view example = "t = track.add('Loop'); c = audio.add(t, '/samples/break 120bpm.wav', at=1); audio.pin(c, at=0.52s, beat=2); audio.unpin(c, at=0.52s)";

    struct Args { ClipRef clip; std::optional<double> at; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("clip", &Args::clip, "Audio clip"),
        arg ("at",   &Args::at,   "Place in the file; without it, every pin goes").range (0, 36000, Unit::seconds)
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct AudioRecount
{
    static constexpr std::string_view id = "audio.recount";
    static constexpr std::string_view doc = "Count the beats of audio clips twice or half as fast, when their tempo was found at 70 instead of 140.";
    static constexpr std::string_view example = "t = track.add('Loop'); c = audio.add(t, '/samples/break 120bpm.wav', at=1); audio.recount(c, by=half)";

    struct Args { std::vector<ClipRef> clips; std::string by; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("clips", &Args::clips, "Audio clips"),
        arg ("by",    &Args::by,    "double or half")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct AudioNormalize
{
    static constexpr std::string_view id = "audio.normalize";
    static constexpr std::string_view doc = "Set the gain of audio clips so that the loudest moment of what each plays reaches a level.";
    static constexpr std::string_view example = "t = track.add('Loop'); c = audio.add(t, '/samples/break 120bpm.wav', at=1); audio.normalize(c)";

    struct Args { std::vector<ClipRef> clips; std::optional<double> to; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("clips", &Args::clips, "Audio clips"),
        arg ("to",    &Args::to,    "Level of the loudest sample; -0.3dB otherwise").range (-60, 0, Unit::decibels)
    };

    static Result<Out> run (Transaction&, const Args&);
};

void addAudioEditCommands (Registry&);
}
