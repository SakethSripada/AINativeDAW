#pragma once

#include "commands/Registry.h"

namespace daw::commands
{
struct GrooveTake
{
    static constexpr std::string_view id = "groove.take";
    static constexpr std::string_view doc = "Play the song, or one pattern, with the timing and loudness of the notes in a clip or pattern. No notes change.";
    static constexpr std::string_view example = "h = track.add('Hat'); a = pattern.add(h, notes='1v110 1.3v70 2v110 2.3v70'); b = pattern.add(h, notes='1..4.5/.25'); groove.take(a, to=b)";

    struct Args { NoteSource from; std::optional<PatternRef> to; std::optional<TrackRef> track; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("from",  &Args::from,  "Pattern or clip whose playing to copy, measured in sixteenths"),
        arg ("to",    &Args::to,    "Pattern to play that way; the whole song without"),
        arg ("track", &Args::track, "Listen only to this track's notes, such as the hat of a beat")
    };

    static Result<Out> run (Transaction&, const Args&);
};

/** Also swing and groove as properties of the song, of patterns and of tracks. */
void addGrooveCommands (Registry&);
}
