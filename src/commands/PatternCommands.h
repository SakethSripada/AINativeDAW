#pragma once

#include "commands/ClipEdits.h"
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

struct PatternRepeat
{
    static constexpr std::string_view id = "pattern.repeat";
    static constexpr std::string_view doc = "Make a pattern longer by filling the new part with what is there, so that the song sounds the same and each round can be changed by itself.";
    static constexpr std::string_view example = "k = track.add('Kick'); c = clip.add(k, at=1, len=4bar, notes='1 3'); pattern.repeat(c, to=4bar)";

    struct Args { NoteSource pattern; Beats to; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("pattern", &Args::pattern, "Pattern to lengthen, or a clip that doesn't share its pattern"),
        arg ("to",      &Args::to,      "Its new length")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct ClipAdd
{
    static constexpr std::string_view id = "clip.add";
    static constexpr std::string_view doc = "Add a clip with a new pattern. A clip longer than its pattern loops it.";
    static constexpr std::string_view example = "k = track.add('Kick'); c = clip.add(k, at=1, len=4bar, notes='1 2.75 | 1 2.5')";

    struct Args { TrackRef track; notation::Position at; std::optional<Beats> len; std::optional<Notes> notes; std::optional<std::string> name; std::optional<Beats> loop = {}; std::optional<std::string> over = {}; };
    using Out = ClipRef;

    static constexpr auto args = std::tuple {
        arg ("track", &Args::track, "Track or group that plays it"),
        arg ("at",    &Args::at,    "Start, bar[.beat]"),
        arg ("len",   &Args::len,   "Length; otherwise one pass of the pattern"),
        arg ("notes", &Args::notes, "Note notation; the pattern is as long as its notes, rounded up to whole bars"),
        arg ("name",  &Args::name,  "Name of the pattern"),
        arg ("over",  &Args::over,  overDoc),
        arg ("loop",  &Args::loop,  "Length of the pattern, which repeats to the end of the clip, e.g. 4bar")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct ClipPlace
{
    static constexpr std::string_view id = "clip.place";
    static constexpr std::string_view doc = "Add a clip that uses an existing pattern. Editing the pattern changes all its clips.";
    static constexpr std::string_view example = "k = track.add('Kick'); p = pattern.add(k, notes='1 3'); c = clip.place(p, at=5, len=8bar)";

    struct Args { PatternRef pattern; notation::Position at; std::optional<Beats> len, offset; std::optional<std::string> over = {}; };
    using Out = ClipRef;

    static constexpr auto args = std::tuple {
        arg ("pattern", &Args::pattern, "Pattern to place"),
        arg ("at",      &Args::at,      "Start, bar[.beat]"),
        arg ("len",     &Args::len,     "Length; otherwise one pass of the pattern"),
        arg ("offset",  &Args::offset,  "How far into the pattern it starts"),
        arg ("over",    &Args::over,    overDoc)
    };

    static Result<Out> run (Transaction&, const Args&);
};

/** What the notation of this pattern's notes needs to know. */
notation::NotesContext notesContext (const Project&, const juce::ValueTree& pattern, const std::vector<notation::Lane>& lanes);

/** The notes meant for a pattern. If they are written as text and a lane is wrong, the error
    names the lanes it has. */
Result<notation::ChannelNotes> readNotes (const Project&, const juce::ValueTree& pattern, const Notes&, std::optional<notation::Ticks> ticksPerBar = {});

/** Patterns that were called like their track go on being called like it. Others keep the names they were given. */
void renamePatternsWith (Transaction&, const te::Track&, const std::string& before, const std::string& now);

void addPatternCommands (Registry&);
}
