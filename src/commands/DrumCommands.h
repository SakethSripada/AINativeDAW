#pragma once

#include "commands/Registry.h"

/** Beats that are made of several drums. */
namespace daw::commands
{
struct DrumAdd
{
    static constexpr std::string_view id = "drum.add";
    static constexpr std::string_view doc = "Add a single drum to a group of drums, or to a track that plays a drum or a kit. Such a track becomes a group of what it played and the new drum. "
                                             "Its clips then belong to the group and play the same beat, in which the new drum has a row of its own.";
    static constexpr std::string_view example = "d = sound.add('Clean Kick'); clip.add(d, at=1, notes='1 3'); s = drum.add(d, 'Crack Snare')";

    struct Args { TrackRef to; std::optional<std::string> sound, name; };
    using Out = TrackRef;

    static constexpr auto args = std::tuple {
        arg ("to",    &Args::to,    "The drums it joins"),
        arg ("sound", &Args::sound, "What it plays; without it an empty track is added, for a sample"),
        arg ("name",  &Args::name,  "Name of its track; otherwise it follows the sound")
    };

    static Result<Out> run (Transaction&, const Args&);
};

void addDrumCommands (Registry&);
}
