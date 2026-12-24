#pragma once

#include "commands/ClipEdits.h"
#include "commands/Registry.h"

/** What can be done to any clip, whether it holds notes or audio. */
namespace daw::commands
{
struct ClipCopy
{
    static constexpr std::string_view id = "clip.copy";
    static constexpr std::string_view doc = "Copy clips to another time, keeping their spacing. Copies of note clips share the same patterns.";
    static constexpr std::string_view example = "k = track.add('Kick'); c = clip.add(k, at=1, notes='1 3'); clip.copy(c, to=2, times=3)";

    struct Args { std::vector<ClipRef> clips; notation::Position to; int times = 1; std::optional<std::string> over = {}; std::optional<bool> automation = {}; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("clips", &Args::clips, "Clips to copy"),
        arg ("to",    &Args::to,    "Where the first of them goes"),
        arg ("times", &Args::times, "Number of copies, end to end").range (1, 999).optional(),
        arg ("over",  &Args::over,  overDoc),
        arg ("automation", &Args::automation, automationDoc)
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct ClipMove
{
    static constexpr std::string_view id = "clip.move";
    static constexpr std::string_view doc = "Move clips to another time, keeping their spacing, and to another track if one is given. A clip that shares its notes with others that stay gets its own copy of them.";
    static constexpr std::string_view example = "k = track.add('Kick'); c = clip.add(k, at=1, notes='1 3'); clip.move(c, to=5)";

    struct Args { std::vector<ClipRef> clips; notation::Position to; std::optional<TrackRef> track; std::optional<std::string> over = {}; std::optional<bool> automation = {}; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("clips", &Args::clips, "Clips to move"),
        arg ("to",    &Args::to,    "Where the first of them goes"),
        arg ("track", &Args::track, "Another track for them"),
        arg ("over",  &Args::over,  overDoc),
        arg ("automation", &Args::automation, automationDoc)
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct ClipTrim
{
    static constexpr std::string_view id = "clip.trim";
    static constexpr std::string_view doc = "Move the start or end of a clip. Its notes or audio stay where they are in the song.";
    static constexpr std::string_view example = "k = track.add('Kick'); c = clip.add(k, at=1, len=4bar, notes='1 3'); clip.trim(c, start=2, end=4)";

    struct Args { ClipRef clip; std::optional<notation::Position> start, end; std::optional<std::string> over = {}; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("clip",  &Args::clip,  "Clip to trim"),
        arg ("start", &Args::start, "New start, bar[.beat]"),
        arg ("end",   &Args::end,   "New end, bar[.beat]"),
        arg ("over",  &Args::over,  overDoc)
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct ClipSplit
{
    static constexpr std::string_view id = "clip.split";
    static constexpr std::string_view doc = "Cut a clip in two. Returns the second part. Both go on sharing their notes, unless the second gets its own.";
    static constexpr std::string_view example = "k = track.add('Kick'); c = clip.add(k, at=1, len=4bar, notes='1 3'); d = clip.split(c, at=3)";

    struct Args { ClipRef clip; notation::Position at; bool own = false; };
    using Out = ClipRef;

    static constexpr auto args = std::tuple {
        arg ("clip", &Args::clip, "Clip to cut"),
        arg ("at",   &Args::at,   "Song position of the cut"),
        arg ("own",  &Args::own,  "on gives the second part its own notes, to change them there alone").optional()
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct ClipCutUnder
{
    static constexpr std::string_view id = "clip.cutUnder";
    static constexpr std::string_view doc = "Cut away what these clips cover of others on their track, so that only they play there.";
    static constexpr std::string_view example = "k = track.add('Kick'); clip.add(k, at=1, len=4bar, notes='1 3'); c = clip.add(k, at=2, len=1bar, notes='1'); clip.cutUnder(c)";

    struct Args { std::vector<ClipRef> clips; };
    using Out = Ok;

    static constexpr auto args = std::tuple { arg ("clips", &Args::clips, "Clips that stay as they are") };

    static Result<Out> run (Transaction&, const Args&);
};

struct ClipCrossfade
{
    static constexpr std::string_view id = "clip.crossfade";
    static constexpr std::string_view doc = "Fade audio clips that overlap on a track into each other, at equal power. With len, clips that only touch are made to overlap by that much first, "
                                            "as far as their files go on. Moving a clip with over=fade keeps its crossfades right.";
    static constexpr std::string_view example = "t = track.add('Take'); a = audio.add(t, '/samples/song.wav', at=1); b = clip.split(a, at=3); clip.crossfade([a, b], len=1)";

    struct Args { std::vector<ClipRef> clips; std::optional<Beats> len; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("clips", &Args::clips, "Audio clips, whose neighbors take part as well"),
        arg ("len",   &Args::len,   "Length of the overlap for clips that touch")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct ClipUnique
{
    static constexpr std::string_view id = "clip.unique";
    static constexpr std::string_view doc = "Give clips their own copy of their pattern, so they can be edited without changing other clips.";
    static constexpr std::string_view example = "k = track.add('Kick'); p = pattern.add(k, notes='1 3'); c = clip.place(p, at=1); clip.place(p, at=2); q = clip.unique(c)";

    struct Args { std::vector<ClipRef> clips; std::optional<bool> crop = {}; };
    using Out = PatternRef;

    static constexpr auto args = std::tuple {
        arg ("clips", &Args::clips, "Clips of one pattern; they will share the new one"),
        arg ("crop",  &Args::crop,  "On makes it only as long as the clip, with the notes that play in it. For one clip that starts on a bar of its pattern")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct ClipDelete
{
    static constexpr std::string_view id = "clip.delete";
    static constexpr std::string_view doc = "Delete clips. The patterns of note clips stay.";
    static constexpr std::string_view example = "k = track.add('Kick'); c = clip.add(k, at=1, notes='1 3'); clip.delete(c)";

    struct Args { std::vector<ClipRef> clips; };
    using Out = Ok;

    static constexpr auto args = std::tuple { arg ("clips", &Args::clips, "Clips to delete") };

    static Result<Out> run (Transaction&, const Args&);
};

struct TakeFile
{
    static constexpr std::string_view id = "take.file";
    static constexpr std::string_view doc = "Give one of the takes of an audio clip another file, for example when it was moved. clip.take chooses the one that plays.";
    static constexpr std::string_view example = "t = track.add('Vox'); c = audio.add(t, '/samples/break 120bpm.wav', at=1); take.file(c, take=1, file='/samples/break 120bpm.wav')";

    struct Args { ClipRef clip; int take; std::string file; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("clip", &Args::clip, "Audio clip"),
        arg ("take", &Args::take, "Its number, from 1").range (1, 1000),
        arg ("file", &Args::file, "Whole path of the audio file")
    };

    static Result<Out> run (Transaction&, const Args&);
};

void addClipCommands (Registry&);
}
