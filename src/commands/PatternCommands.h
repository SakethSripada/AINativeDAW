#pragma once

#include "commands/Registry.h"
#include "notation/Notes.h"

namespace daw::commands
{
struct PatternAdd
{
    static constexpr std::string_view id = "pattern.add";
    static constexpr std::string_view doc = "Add a pattern to a track or group without placing it on the timeline.";
    static constexpr std::string_view example = "k = track.add('Kick'); p = pattern.add(k, len=1bar, notes='1 2.75 3.5')";

    struct Args { TrackRef track; std::optional<Beats> len; std::optional<Notes> notes; std::optional<std::string> name; };
    using Out = PatternRef;

    static constexpr auto args = std::tuple {
        arg ("track", &Args::track, "Track or group that plays it"),
        arg ("len",   &Args::len,   "Length; otherwise the notes rounded up to whole bars"),
        arg ("notes", &Args::notes, "Note notation"),
        arg ("name",  &Args::name,  "Name; otherwise made from the track's")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct PatternCopy
{
    static constexpr std::string_view id = "pattern.copy";
    static constexpr std::string_view doc = "Copy a pattern, to make a variation of it.";
    static constexpr std::string_view example = "k = track.add('Kick'); p = pattern.add(k, notes='1 3'); q = pattern.copy(p)";

    struct Args { PatternRef pattern; std::optional<std::string> name; };
    using Out = PatternRef;

    static constexpr auto args = std::tuple {
        arg ("pattern", &Args::pattern, "Pattern to copy"),
        arg ("name",    &Args::name,    "Name of the copy")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct PatternDelete
{
    static constexpr std::string_view id = "pattern.delete";
    static constexpr std::string_view doc = "Delete patterns and every clip that uses them.";
    static constexpr std::string_view example = "k = track.add('Kick'); p = pattern.add(k, notes='1 3'); pattern.delete(p)";

    struct Args { std::vector<PatternRef> patterns; };
    using Out = Ok;

    static constexpr auto args = std::tuple { arg ("patterns", &Args::patterns, "Patterns to delete") };

    static Result<Out> run (Transaction&, const Args&);
};

struct ClipAdd
{
    static constexpr std::string_view id = "clip.add";
    static constexpr std::string_view doc = "Add a clip with a new pattern. A clip longer than its pattern loops it.";
    static constexpr std::string_view example = "k = track.add('Kick'); c = clip.add(k, at=1, len=4bar, notes='1 2.75 | 1 2.5')";

    struct Args { TrackRef track; notation::Position at; std::optional<Beats> len; std::optional<Notes> notes; std::optional<std::string> name; };
    using Out = ClipRef;

    static constexpr auto args = std::tuple {
        arg ("track", &Args::track, "Track or group that plays it"),
        arg ("at",    &Args::at,    "Start, bar[.beat]"),
        arg ("len",   &Args::len,   "Length; otherwise one pass of the pattern"),
        arg ("notes", &Args::notes, "Note notation; the pattern is as long as its notes, rounded up to whole bars"),
        arg ("name",  &Args::name,  "Name of the pattern")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct ClipPlace
{
    static constexpr std::string_view id = "clip.place";
    static constexpr std::string_view doc = "Add a clip that uses an existing pattern. Editing the pattern changes all its clips.";
    static constexpr std::string_view example = "k = track.add('Kick'); p = pattern.add(k, notes='1 3'); c = clip.place(p, at=5, len=8bar)";

    struct Args { PatternRef pattern; notation::Position at; std::optional<Beats> len, offset; };
    using Out = ClipRef;

    static constexpr auto args = std::tuple {
        arg ("pattern", &Args::pattern, "Pattern to place"),
        arg ("at",      &Args::at,      "Start, bar[.beat]"),
        arg ("len",     &Args::len,     "Length; otherwise one pass of the pattern"),
        arg ("offset",  &Args::offset,  "How far into the pattern it starts")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct ClipCopy
{
    static constexpr std::string_view id = "clip.copy";
    static constexpr std::string_view doc = "Copy clips to another time, keeping their spacing. The copies share the same patterns.";
    static constexpr std::string_view example = "k = track.add('Kick'); c = clip.add(k, at=1, notes='1 3'); clip.copy(c, to=2, times=3)";

    struct Args { std::vector<ClipRef> clips; notation::Position to; int times = 1; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("clips", &Args::clips, "Clips to copy"),
        arg ("to",    &Args::to,    "Where the first of them goes"),
        arg ("times", &Args::times, "Number of copies, end to end").range (1, 999).optional()
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct ClipMove
{
    static constexpr std::string_view id = "clip.move";
    static constexpr std::string_view doc = "Move clips to another time, keeping their spacing.";
    static constexpr std::string_view example = "k = track.add('Kick'); c = clip.add(k, at=1, notes='1 3'); clip.move(c, to=5)";

    struct Args { std::vector<ClipRef> clips; notation::Position to; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("clips", &Args::clips, "Clips to move"),
        arg ("to",    &Args::to,    "Where the first of them goes")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct ClipTrim
{
    static constexpr std::string_view id = "clip.trim";
    static constexpr std::string_view doc = "Move the start or end of a clip. Its notes stay where they are in the song.";
    static constexpr std::string_view example = "k = track.add('Kick'); c = clip.add(k, at=1, len=4bar, notes='1 3'); clip.trim(c, start=2, end=4)";

    struct Args { ClipRef clip; std::optional<notation::Position> start, end; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("clip",  &Args::clip,  "Clip to trim"),
        arg ("start", &Args::start, "New start, bar[.beat]"),
        arg ("end",   &Args::end,   "New end, bar[.beat]")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct ClipSplit
{
    static constexpr std::string_view id = "clip.split";
    static constexpr std::string_view doc = "Cut a clip in two. Returns the second part.";
    static constexpr std::string_view example = "k = track.add('Kick'); c = clip.add(k, at=1, len=4bar, notes='1 3'); d = clip.split(c, at=3)";

    struct Args { ClipRef clip; notation::Position at; };
    using Out = ClipRef;

    static constexpr auto args = std::tuple {
        arg ("clip", &Args::clip, "Clip to cut"),
        arg ("at",   &Args::at,   "Song position of the cut")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct ClipUnique
{
    static constexpr std::string_view id = "clip.unique";
    static constexpr std::string_view doc = "Give clips their own copy of their pattern, so they can be edited without changing other clips.";
    static constexpr std::string_view example = "k = track.add('Kick'); p = pattern.add(k, notes='1 3'); c = clip.place(p, at=1); clip.place(p, at=2); q = clip.unique(c)";

    struct Args { std::vector<ClipRef> clips; };
    using Out = PatternRef;

    static constexpr auto args = std::tuple { arg ("clips", &Args::clips, "Clips of one pattern; they will share the new one") };

    static Result<Out> run (Transaction&, const Args&);
};

struct ClipDelete
{
    static constexpr std::string_view id = "clip.delete";
    static constexpr std::string_view doc = "Delete clips. Their patterns stay.";
    static constexpr std::string_view example = "k = track.add('Kick'); c = clip.add(k, at=1, notes='1 3'); clip.delete(c)";

    struct Args { std::vector<ClipRef> clips; };
    using Out = Ok;

    static constexpr auto args = std::tuple { arg ("clips", &Args::clips, "Clips to delete") };

    static Result<Out> run (Transaction&, const Args&);
};

/** What the notation of this pattern's notes needs to know. */
notation::NotesContext notesContext (const Project&, const juce::ValueTree& pattern, const std::vector<notation::Lane>& lanes);

/** The notes meant for a pattern. If they are written as text and a lane is wrong, the error
    names the lanes it has. */
Result<notation::ChannelNotes> readNotes (const Project&, const juce::ValueTree& pattern, const Notes&);

void addPatternCommands (Registry&);
}
