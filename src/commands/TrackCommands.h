#pragma once

#include "commands/Registry.h"

namespace daw::commands
{
struct TrackAdd
{
    static constexpr std::string_view id = "track.add";
    static constexpr std::string_view doc = "Add a track for an instrument or for audio.";
    static constexpr std::string_view example = "k = track.add('Kick')";

    struct Args { std::string name; std::optional<TrackRef> in, after; };
    using Out = TrackRef;

    static constexpr auto args = std::tuple {
        arg ("name",  &Args::name,  "Name of the track"),
        arg ("in",    &Args::in,    "Group to put it in"),
        arg ("after", &Args::after, "Track to put it below; otherwise it goes last")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct TrackGroup
{
    static constexpr std::string_view id = "track.group";
    static constexpr std::string_view doc = "Add a group. Its tracks play through its fader and devices, and its patterns hold notes for all of them.";
    static constexpr std::string_view example = "a = track.add('Kick'); b = track.add('Clap'); g = track.group('Drums', [a, b])";

    struct Args { std::string name; std::optional<std::vector<TrackRef>> tracks; };
    using Out = TrackRef;

    static constexpr auto args = std::tuple {
        arg ("name",   &Args::name,   "Name of the group"),
        arg ("tracks", &Args::tracks, "Tracks to move into it")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct TrackUngroup
{
    static constexpr std::string_view id = "track.ungroup";
    static constexpr std::string_view doc = "Take tracks out of their groups and remove the groups. Clips of a group become clips of each track in it; its fader and devices go.";
    static constexpr std::string_view example = "a = track.add('Kick'); b = track.add('Clap'); g = track.group('Drums', [a, b]); clip.add(g, at=1, notes='Kick: 1 3'); track.ungroup(g)";

    struct Args { std::vector<TrackRef> groups; };
    using Out = Ok;

    static constexpr auto args = std::tuple { arg ("groups", &Args::groups, "Groups to dissolve") };

    static Result<Out> run (Transaction&, const Args&);
};

struct TrackMove
{
    static constexpr std::string_view id = "track.move";
    static constexpr std::string_view doc = "Move tracks to another place in the list, or into or out of a group.";
    static constexpr std::string_view example = "a = track.add('Kick'); b = track.add('Clap'); track.move(a, after=b)";

    struct Args { std::vector<TrackRef> tracks; std::optional<TrackRef> after, in; std::optional<bool> top = {}; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("tracks", &Args::tracks, "Tracks to move"),
        arg ("after",  &Args::after,  "Put them below this track, in the same group as it"),
        arg ("in",     &Args::in,     "Put them last in this group. With neither, they go to the top of the list"),
        arg ("top",    &Args::top,    "On with in puts them first in the group instead")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct TrackCopy
{
    static constexpr std::string_view id = "track.copy";
    static constexpr std::string_view doc = "Copy a track or group with its devices, patterns and clips. The copy's patterns are separate.";
    static constexpr std::string_view example = "a = track.add('Lead'); b = track.copy(a, name='Lead double')";

    struct Args { TrackRef track; std::optional<std::string> name; };
    using Out = TrackRef;

    static constexpr auto args = std::tuple {
        arg ("track", &Args::track, "Track to copy"),
        arg ("name",  &Args::name,  "Name of the copy")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct TrackDelete
{
    static constexpr std::string_view id = "track.delete";
    static constexpr std::string_view doc = "Delete tracks with everything on them. Deleting a group deletes its tracks.";
    static constexpr std::string_view example = "a = track.add('Kick'); track.delete(a)";

    struct Args { std::vector<TrackRef> tracks; };
    using Out = Ok;

    static constexpr auto args = std::tuple { arg ("tracks", &Args::tracks, "Tracks to delete") };

    static Result<Out> run (Transaction&, const Args&);
};

void addTrackCommands (Registry&);
}
