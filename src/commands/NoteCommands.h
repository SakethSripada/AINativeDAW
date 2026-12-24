#pragma once

#include "commands/Registry.h"

namespace daw::commands
{
struct NotesSet
{
    static constexpr std::string_view id = "notes.set";
    static constexpr std::string_view doc = "Replace the notes of every lane that is written. Lanes left out keep theirs.";
    static constexpr std::string_view example = "k = track.add('Kick'); p = pattern.add(k); notes.set(p, '1 2.75 3.5')";

    struct Args { NoteSource pattern; Notes notes; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("pattern", &Args::pattern, "Pattern, or a clip that doesn't share its pattern"),
        arg ("notes",   &Args::notes,   "Note notation")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct NotesPut
{
    static constexpr std::string_view id = "notes.put";
    static constexpr std::string_view doc = "Replace the notes in some bars. The notation starts at the first of them.";
    static constexpr std::string_view example = "k = track.add('Kick'); p = pattern.add(k, len=4bar, notes='1 3 | %*3'); notes.put(p, bars=4, notes='1 2 3 4')";

    struct Args { NoteSource pattern; BarRange bars; Notes notes; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("pattern", &Args::pattern, "Pattern, or a clip that doesn't share its pattern"),
        arg ("bars",    &Args::bars,    "Bars of the pattern to replace: 3, or 3..5 for bars 3 and 4"),
        arg ("notes",   &Args::notes,   "Note notation")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct NotesAdd
{
    static constexpr std::string_view id = "notes.add";
    static constexpr std::string_view doc = "Add notes and keep the ones that are there.";
    static constexpr std::string_view example = "k = track.add('Kick'); p = pattern.add(k, notes='1 3'); notes.add(p, '2.5')";

    struct Args { NoteSource pattern; Notes notes; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("pattern", &Args::pattern, "Pattern, or a clip that doesn't share its pattern"),
        arg ("notes",   &Args::notes,   "Note notation")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct NotesDelete
{
    static constexpr std::string_view id = "notes.delete";
    static constexpr std::string_view doc = "Delete the notes that match, or all of them.";
    static constexpr std::string_view example = "k = track.add('Kick'); p = pattern.add(k, notes='1 3v20'); notes.delete(p, where='vel<30')";

    struct Args { NoteSource pattern; std::optional<std::string> where; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("pattern", &Args::pattern, "Pattern, or a clip that doesn't share its pattern"),
        arg ("where",   &Args::where,   "Conditions, all of which must hold: 'Hat, bar=2, beat>=3, vel<30, pitch=C4, slide'")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct NotesMap
{
    static constexpr std::string_view id = "notes.map";
    static constexpr std::string_view doc = "Change matching notes. A plain value replaces; '+10', '-10' and '*0.8' adjust.";
    static constexpr std::string_view example = "k = track.add('Kick'); p = pattern.add(k, notes='1 3'); notes.map(p, where='beat>=3', vel='*0.8', shift=0.05)";

    struct Args { NoteSource pattern; std::optional<std::string> where, vel, len, pitch, shift, pan, chance; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("pattern", &Args::pattern, "Pattern, or a clip that doesn't share its pattern"),
        arg ("where",   &Args::where,   "Conditions, as for notes.delete"),
        arg ("vel",     &Args::vel,     "Velocity, 1..127"),
        arg ("len",     &Args::len,     "Length in beats"),
        arg ("pitch",   &Args::pitch,   "A pitch such as C4, or semitones as '+12'"),
        arg ("shift",   &Args::shift,   "Beats to move by; negative is earlier"),
        arg ("pan",     &Args::pan,     "-100..100; write =-30 to set a negative value"),
        arg ("chance",  &Args::chance,  "Percent chance of playing")
    };

    static Result<Out> run (Transaction&, const Args&);
};

/** The pattern whose notes may be edited through this ref. A clip that shares its pattern
    is refused, so that editing one clip never changes others unnoticed. */
Result<juce::ValueTree> editablePattern (const Transaction&, NoteSource);

/** Gives the notes that match `where` in each lane to a function, which may change, add and remove
    any, and writes the result back among the others. */
Status editNotes (Transaction&, NoteSource, const std::optional<std::string>& where, const std::function<void (std::vector<notation::Note>& chosen, notation::Ticks patternLength)>&);

void addNoteCommands (Registry&);
}
