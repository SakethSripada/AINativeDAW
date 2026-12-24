#pragma once

#include "commands/Registry.h"

namespace daw::commands
{
struct TrackIsolate
{
    static constexpr std::string_view id = "track.isolate";
    static constexpr std::string_view doc = "Hear only these tracks. Doing it again with the same ones brings back the solos there were before.";
    static constexpr std::string_view example = "a = track.add('Kick'); b = track.add('Clap'); b.solo = on; track.isolate(a)";

    struct Args { std::vector<TrackRef> tracks; };
    using Out = Ok;

    static constexpr auto args = std::tuple { arg ("tracks", &Args::tracks, "Tracks or groups to hear") };

    static Result<Out> run (Transaction&, const Args&);
};

struct TrackUnsolo
{
    static constexpr std::string_view id = "track.unsolo";
    static constexpr std::string_view doc = "Turn every solo off, so that all tracks are heard.";
    static constexpr std::string_view example = "a = track.add('Kick'); a.solo = on; track.unsolo()";

    struct Args {};
    using Out = Ok;

    static constexpr auto args = std::tuple {};

    static Result<Out> run (Transaction&, const Args&);
};

/** Forgets the solos from before track.isolate, because others were set since. */
void forgetIsolation (Transaction&);

void addSoloCommands (Registry&);
}
