#include "NoteToolCommands.h"
#include "commands/NoteCommands.h"
#include "model/Ids.h"
#include "model/MusicalKey.h"
#include "notation/NoteTools.h"

namespace daw::commands
{
namespace
{
using notation::Ticks;
using notation::ticksPerBeat;
using List = std::vector<notation::Note>;
namespace tools = notation::tools;

Result<Ok> done (Status status)
{
    if (! status) return status.error();
    return Ok {};
}

Ticks beatsOr (const std::optional<Beats>& given, Ticks usual)     { return given ? given->ticks : usual; }
}

Result<Ok> NotesQuantise::run (Transaction& t, const Args& a)
{
    const tools::Quantise how { beatsOr (a.grid, ticksPerBeat / 4), a.strength * 0.01, a.swing * 0.01, a.ends };
    if (how.grid < 1) return Error { "grid: needs to be more than 0" };
    return done (editNotes (t, a.pattern, a.where, [&] (List& notes, Ticks length) { tools::quantise (notes, how, length); }));
}

Result<Ok> NotesStrum::run (Transaction& t, const Args& a)
{
    const auto stroke = a.stroke == "up" ? tools::Stroke::up : a.stroke == "down" ? tools::Stroke::down : tools::Stroke::alternate;
    if (stroke == tools::Stroke::alternate && a.stroke != "alternate") return Error { "stroke: '" + a.stroke + "' should be up, down or alternate" };
    bool hasChords = false, hasNotes = false;

    const auto status = editNotes (t, a.pattern, a.where, [&] (List& notes, Ticks)
    {
        hasNotes = true;
        hasChords = tools::strum (notes, beatsOr (a.time, ticksPerBeat / 16), stroke, a.tilt * 0.01) || hasChords;
    });

    if (status && hasNotes && ! hasChords) t.notice ("no notes start together, so there is no chord to strum; to strum one again, undo first or bring its notes together with notes.quantise");
    return done (status);
}

Result<Ok> NotesFlam::run (Transaction& t, const Args& a)
{
    const auto apart = beatsOr (a.time, ticksPerBeat / 16);
    if (apart < 1) return Error { "time: needs to be more than 0" };
    return done (editNotes (t, a.pattern, a.where, [&] (List& notes, Ticks) { tools::flam (notes, apart, a.count, a.vel * 0.01); }));
}

Result<Ok> NotesChop::run (Transaction& t, const Args& a)
{
    // A slip such as 0.001 would fill the project with notes.
    if (a.len.ticks < ticksPerBeat / 64) return Error { "len: pieces need to last 1/64 of a beat or more" };
    return done (editNotes (t, a.pattern, a.where, [&] (List& notes, Ticks) { tools::chop (notes, a.len.ticks); }));
}

Result<Ok> NotesLegato::run (Transaction& t, const Args& a)
{
    const auto gap = (Ticks) std::llround (a.gap * (double) ticksPerBeat);
    return done (editNotes (t, a.pattern, a.where, [&] (List& notes, Ticks length) { tools::legato (notes, gap, length); }));
}

Result<Ok> NotesChord::run (Transaction& t, const Args& a)
{
    const auto* chord = dsp::findChord (a.type);

    if (chord == nullptr)
    {
        std::string names;
        for (auto& c : dsp::chordShapes()) names += (names.empty() ? "" : " ") + std::string (c.id);
        return Error { "type: '" + a.type + "' is not a chord; those are " + names };
    }

    std::optional<MusicalKey> key;

    if (a.inKey)
    {
        key = MusicalKey::parse (t.project.edit().state.getChildWithName (ids::project)[ids::key].toString());
        if (! key) return Error { "inKey: the song has no key; set song.key first" };
    }

    return done (editNotes (t, a.pattern, a.where, [&] (List& notes, Ticks)
    {
        tools::addChords (notes, [&] (int pitch) { return chordIntervals (pitch, *chord, key); });
    }));
}

Result<Ok> NotesHumanise::run (Transaction& t, const Args& a)
{
    const tools::Humanise how { beatsOr (a.time, ticksPerBeat / 48), a.vel, a.len * 0.01, (unsigned) a.seed };
    return done (editNotes (t, a.pattern, a.where, [&] (List& notes, Ticks length) { tools::humanise (notes, how, length); }));
}

void addNoteToolCommands (Registry& r)
{
    r.add<NotesQuantise>();
    r.add<NotesStrum>();
    r.add<NotesFlam>();
    r.add<NotesChop>();
    r.add<NotesLegato>();
    r.add<NotesChord>();
    r.add<NotesHumanise>();
}
}
