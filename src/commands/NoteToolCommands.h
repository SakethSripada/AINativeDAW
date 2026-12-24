#pragma once

#include "commands/Registry.h"

/** The usual jobs on the notes that are there: timing, chords, repeats. The piano roll does them
    with the same functions, which are in notation/NoteTools.h. */
namespace daw::commands
{
inline constexpr std::string_view notesArgument = "Pattern, or a clip that doesn't share its pattern";
inline constexpr std::string_view whereArgument = "Conditions, as for notes.delete; all notes without";

struct NotesQuantise
{
    static constexpr std::string_view id = "notes.quantise";
    static constexpr std::string_view doc = "Move notes to the grid, or part of the way. To swing without changing notes, set swing on the song, pattern or track.";
    static constexpr std::string_view example = "k = track.add('Kick'); p = pattern.add(k, notes='1.04 2.2 3'); notes.quantise(p, grid=1/4, strength=50%)";

    struct Args { NoteSource pattern; std::optional<Beats> grid; double strength = 100, swing = 0; bool ends = false; std::optional<std::string> where; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("pattern",  &Args::pattern,  notesArgument),
        arg ("grid",     &Args::grid,     "Beats between lines; 1/4, a sixteenth, without"),
        arg ("strength", &Args::strength, "How far notes move: 50 halves each distance").range (0, 100, Unit::percent).optional(),
        arg ("swing",    &Args::swing,    "How late every second line is: 100 is half a step, 67 triplets").range (0, 100, Unit::percent).optional(),
        arg ("ends",     &Args::ends,     "Also put the ends on the grid").optional(),
        arg ("where",    &Args::where,    whereArgument)
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct NotesStrum
{
    static constexpr std::string_view id = "notes.strum";
    static constexpr std::string_view doc = "Play the notes of chords one after the other, like a hand across strings. They still end together.";
    static constexpr std::string_view example = "k = track.add('Keys'); p = pattern.add(k, notes='{Am7}@1:2 {F}@3:2'); notes.strum(p, time=1/8, stroke=alternate)";

    struct Args { NoteSource pattern; std::optional<Beats> time; std::string stroke = "up"; double tilt = 0; std::optional<std::string> where; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("pattern", &Args::pattern, notesArgument),
        arg ("time",    &Args::time,    "Beats from the first note of a chord to the last; 1/16 without"),
        arg ("stroke",  &Args::stroke,  "up from the lowest note, down or alternate").optional(),
        arg ("tilt",    &Args::tilt,    "Softer first notes; below 0 softer last ones").range (-100, 100, Unit::percent).optional(),
        arg ("where",   &Args::where,   whereArgument)
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct NotesFlam
{
    static constexpr std::string_view id = "notes.flam";
    static constexpr std::string_view doc = "Put a softer hit just before each note, or several for a drag. Notes at the very start of a pattern have no room for it.";
    static constexpr std::string_view example = "s = track.add('Snare'); p = pattern.add(s, notes='2 4'); notes.flam(p, where='beat=4')";

    struct Args { NoteSource pattern; std::optional<Beats> time; int count = 1; double vel = 50; std::optional<std::string> where; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("pattern", &Args::pattern, notesArgument),
        arg ("time",    &Args::time,    "Beats between the hits; 1/16 without"),
        arg ("count",   &Args::count,   "Hits before each note").range (1, 8, Unit::none).optional(),
        arg ("vel",     &Args::vel,     "Their velocity, compared with the note").range (1, 100, Unit::percent).optional(),
        arg ("where",   &Args::where,   whereArgument)
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct NotesChop
{
    static constexpr std::string_view id = "notes.chop";
    static constexpr std::string_view doc = "Cut notes into short ones.";
    static constexpr std::string_view example = "h = track.add('Hat'); p = pattern.add(h, notes='1:2 4'); notes.chop(p, len=1/4)";

    struct Args { NoteSource pattern; Beats len; std::optional<std::string> where; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("pattern", &Args::pattern, notesArgument),
        arg ("len",     &Args::len,     "Beats that each piece lasts: 1/4 is a quarter of a beat, a sixteenth note"),
        arg ("where",   &Args::where,   whereArgument)
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct NotesLegato
{
    static constexpr std::string_view id = "notes.legato";
    static constexpr std::string_view doc = "Make each note last until the next one starts.";
    static constexpr std::string_view example = "b = track.add('Bass'); p = pattern.add(b, notes='C2@1:.25 E2@2.5:.25 G2@4:.25'); notes.legato(p)";

    struct Args { NoteSource pattern; double gap = 0; std::optional<std::string> where; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("pattern", &Args::pattern, notesArgument),
        arg ("gap",     &Args::gap,     "Beats of silence before the next note; below 0 they overlap").range (-4, 4, Unit::none).optional(),
        arg ("where",   &Args::where,   whereArgument)
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct NotesChord
{
    static constexpr std::string_view id = "notes.chord";
    static constexpr std::string_view doc = "Turn each note into a chord above it.";
    static constexpr std::string_view example = "k = track.add('Keys'); p = pattern.add(k, notes='A3@1:2 F3@3:2'); song.key = Am; notes.chord(p, type=m7, inKey=on)";

    struct Args { NoteSource pattern; std::string type = "maj"; bool inKey = false; std::optional<std::string> where; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("pattern", &Args::pattern, notesArgument),
        arg ("type",    &Args::type,    "Kind of chord: maj min dim aug sus2 sus4 5 7 maj7 m7 9 m9 add9 and others").optional(),
        arg ("inKey",   &Args::inKey,   "Build the chords from the song's key; type then only says how many notes they have").optional(),
        arg ("where",   &Args::where,   whereArgument)
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct NotesHumanise
{
    static constexpr std::string_view id = "notes.humanise";
    static constexpr std::string_view doc = "Move notes a little off the grid and vary how loud they are.";
    static constexpr std::string_view example = "h = track.add('Hat'); p = pattern.add(h, notes='1..4.5/.5'); notes.humanise(p, time=1/32, vel=12)";

    struct Args { NoteSource pattern; std::optional<Beats> time; int vel = 8; double len = 0; int seed = 1; std::optional<std::string> where; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("pattern", &Args::pattern, notesArgument),
        arg ("time",    &Args::time,    "The most beats a note moves, either way; 1/48 without"),
        arg ("vel",     &Args::vel,     "The most a velocity changes").range (0, 64, Unit::none).optional(),
        arg ("len",     &Args::len,     "The most a length changes").range (0, 90, Unit::percent).optional(),
        arg ("seed",    &Args::seed,    "Another number gives another result").optional(),
        arg ("where",   &Args::where,   whereArgument)
    };

    static Result<Out> run (Transaction&, const Args&);
};

void addNoteToolCommands (Registry&);
}
