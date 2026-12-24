#include "NoteCommands.h"
#include "commands/DrumLanes.h"
#include "commands/NoteFilter.h"
#include "commands/PatternCommands.h"
#include "model/Patterns.h"
#include "notation/Pitch.h"

namespace daw::commands
{
namespace
{
using notation::Note;
using notation::Ticks;

/** Writes the lanes that differ and records one change with the note counts. */
void writeNotes (Transaction& t, const juce::ValueTree& pattern, const notation::ChannelNotes& before, const notation::ChannelNotes& after)
{
    int added = 0, removed = 0;

    for (auto& [channel, notes] : after)
    {
        const auto old = before.find (channel);
        const auto& oldNotes = old != before.end() ? old->second : std::vector<Note>();
        if (notes == oldNotes) continue;

        std::vector<Note> difference;
        std::set_difference (notes.begin(), notes.end(), oldNotes.begin(), oldNotes.end(), std::back_inserter (difference));
        added += (int) difference.size();
        difference.clear();
        std::set_difference (oldNotes.begin(), oldNotes.end(), notes.begin(), notes.end(), std::back_inserter (difference));
        removed += (int) difference.size();

        patterns::setNotes (t.project, pattern, channel, notes);
    }

    if (added + removed > 0)
        t.changed ({ Kind::pattern, Project::numberOf (pattern) }, "notes", "-" + std::to_string (removed), "+" + std::to_string (added));
}

void sortAll (notation::ChannelNotes& channels)
{
    for (auto& [channel, notes] : channels)
        std::sort (notes.begin(), notes.end());
}

/** "90" replaces; "+10", "-10" and "*0.8" adjust. A field that can be negative is only
    adjusted with an explicit sign, so its negative values are written after "=". */
Result<std::function<double (double)>> parseAdjustment (const std::string& text, double scale = 1.0)
{
    const char kind = text.empty() ? 0 : text[0];
    const bool relative = kind == '+' || kind == '-', multiplies = kind == '*', assigns = kind == '=';
    const auto number = parseNumber (multiplies || assigns ? text.substr (1) : text, Unit::none);
    if (! number) return number.error();
    const double value = *number;

    if (multiplies) return std::function<double (double)> ([=] (double x) { return x * value; });
    if (relative)   return std::function<double (double)> ([=] (double x) { return x + value * scale; });
    return std::function<double (double)> ([=] (double) { return value * scale; });
}
}

Result<juce::ValueTree> editablePattern (const Transaction& t, NoteSource source)
{
    if (source.ref.kind == Kind::pattern)
    {
        const auto pattern = patterns::find (t.project, source.ref.number);
        if (pattern.isValid()) return pattern;
        return Error { "there is no " + source.ref.toString() };
    }

    const auto clip = patterns::findPlacement (t.project, source.ref.number);
    if (! clip) return Error { t.project.exists (source.ref) ? source.ref.toString() + " is an audio clip, which has no notes" : "there is no " + source.ref.toString() };

    const Ref pattern { Kind::pattern, Project::numberOf (clip->pattern) };
    const auto uses = patterns::placements (t.project, pattern.number).size();
    if (uses == 1) return clip->pattern;

    return Error { source.ref.toString() + " shares " + pattern.toString() + " with " + std::to_string (uses - 1) + " other clip" + (uses > 2 ? "s" : "")
                     + ". Edit " + pattern.toString() + " to change them all, or call clip.unique(" + source.ref.toString() + ") first" };
}

Result<Ok> NotesSet::run (Transaction& t, const Args& a)
{
    const auto pattern = editablePattern (t, a.pattern);
    if (! pattern) return pattern.error();
    const auto notes = readNotes (t.project, *pattern, a.notes);
    if (! notes) return notes.error();
    writeNotes (t, *pattern, patterns::notesIn (t.project, *pattern), *notes);
    return Ok {};
}

Result<Ok> NotesPut::run (Transaction& t, const Args& a)
{
    const auto pattern = editablePattern (t, a.pattern);
    if (! pattern) return pattern.error();
    const auto notes = readNotes (t.project, *pattern, a.notes);
    if (! notes) return notes.error();

    const auto bar = patterns::ticksPerBar (t.project, *pattern);
    const Ticks from = (a.bars.first - 1) * bar, to = (a.bars.end - 1) * bar;
    const auto before = patterns::notesIn (t.project, *pattern);
    auto after = before;

    for (auto& [channel, list] : *notes)
    {
        auto& lane = after[channel];
        std::erase_if (lane, [&] (auto& n) { return n.start >= from && n.start < to; });

        for (auto n : list)
        {
            n.start += from;
            if (n.start >= to) return Error { "the notes run past bar " + std::to_string (a.bars.end - 1) };
            lane.push_back (n);
        }
    }

    sortAll (after);
    writeNotes (t, *pattern, before, after);
    return Ok {};
}

Result<Ok> NotesAdd::run (Transaction& t, const Args& a)
{
    const auto pattern = editablePattern (t, a.pattern);
    if (! pattern) return pattern.error();
    const auto notes = readNotes (t.project, *pattern, a.notes);
    if (! notes) return notes.error();
    const auto before = patterns::notesIn (t.project, *pattern);
    auto after = before;

    for (auto& [channel, list] : *notes)
        after[channel].insert (after[channel].end(), list.begin(), list.end());

    sortAll (after);
    writeNotes (t, *pattern, before, after);
    return Ok {};
}

Result<Ok> NotesDelete::run (Transaction& t, const Args& a)
{
    const auto pattern = editablePattern (t, a.pattern);
    if (! pattern) return pattern.error();
    const auto lanes = lanesFor (t.project, *pattern);
    const auto matches = parseNoteFilter (a.where.value_or (""), notesContext (t.project, *pattern, lanes));
    if (! matches) return Error { "where: " + matches.error().message };
    const auto before = patterns::notesIn (t.project, *pattern);
    auto after = before;

    for (auto& [channel, notes] : after)
        std::erase_if (notes, [&, c = channel] (auto& n) { return (*matches) (c, n); });

    writeNotes (t, *pattern, before, after);
    return Ok {};
}

Result<Ok> NotesMap::run (Transaction& t, const Args& a)
{
    const auto pattern = editablePattern (t, a.pattern);
    if (! pattern) return pattern.error();
    const auto lanes = lanesFor (t.project, *pattern);
    const auto matches = parseNoteFilter (a.where.value_or (""), notesContext (t.project, *pattern, lanes));
    if (! matches) return Error { "where: " + matches.error().message };

    std::vector<std::function<void (Note&)>> steps;
    Status status = Ok {};

    const auto adjust = [&] (const std::optional<std::string>& text, const char* name, auto Note::* member, double min, double max, double scale = 1.0)
    {
        if (! text || ! status) return;
        const auto change = parseAdjustment (*text, scale);
        if (! change) { status = Error { std::string (name) + ": " + change.error().message }; return; }

        steps.push_back ([=, change = *change] (Note& n)
        {
            using Value = std::remove_reference_t<decltype (n.*member)>;
            n.*member = (Value) std::llround (std::clamp (change ((double) (n.*member)), min, max));
        });
    };

    constexpr double beat = (double) notation::ticksPerBeat;
    adjust (a.vel, "vel", &Note::velocity, 1, 127);
    adjust (a.len, "len", &Note::length, 1, 1.0e9, beat);
    adjust (a.pan, "pan", &Note::pan, -100, 100);
    adjust (a.chance, "chance", &Note::chance, 1, 100);

    if (a.pitch)
    {
        if (const auto pitch = notation::parsePitch (*a.pitch)) steps.push_back ([p = *pitch] (Note& n) { n.pitch = p; });
        else adjust (a.pitch, "pitch", &Note::pitch, 0, 127);
    }

    if (a.shift)
    {
        const auto beats = parseNumber (*a.shift, Unit::none);
        if (! beats) return Error { "shift: " + beats.error().message };
        steps.push_back ([ticks = notation::fromBeats (*beats)] (Note& n) { n.start = std::max<Ticks> (0, n.start + ticks); });
    }

    if (! status) return status.error();
    if (steps.empty()) return Error { "needs something to change: vel, len, pitch, shift, pan or chance" };

    const auto before = patterns::notesIn (t.project, *pattern);
    auto after = before;
    int matched = 0;

    for (auto& [channel, notes] : after)
        for (auto& n : notes)
            if ((*matches) (channel, n))
            {
                ++matched;
                for (auto& step : steps) step (n);
            }

    if (matched == 0) t.notice ("no notes matched");
    sortAll (after);
    writeNotes (t, *pattern, before, after);
    return Ok {};
}

Status editNotes (Transaction& t, NoteSource source, const std::optional<std::string>& where, const std::function<void (std::vector<Note>&, Ticks)>& edit)
{
    const auto pattern = editablePattern (t, source);
    if (! pattern) return pattern.error();
    const auto lanes = lanesFor (t.project, *pattern);
    const auto matches = parseNoteFilter (where.value_or (""), notesContext (t.project, *pattern, lanes));
    if (! matches) return Error { "where: " + matches.error().message };

    const auto before = patterns::notesIn (t.project, *pattern);
    const Ticks length = (juce::int64) (*pattern)[ids::length];
    auto after = before;
    bool hasMatched = false;

    for (auto& [channel, notes] : after)
    {
        const auto others = std::stable_partition (notes.begin(), notes.end(), [&, c = channel] (auto& n) { return n.start < length && (*matches) (c, n); });
        std::vector<Note> chosen (notes.begin(), others);
        if (chosen.empty()) continue;
        hasMatched = true;
        notes.erase (notes.begin(), others);
        edit (chosen, length);
        notes.insert (notes.end(), chosen.begin(), chosen.end());
    }

    if (! hasMatched) t.notice ("no notes matched");
    sortAll (after);
    writeNotes (t, *pattern, before, after);
    return Ok {};
}

void addNoteCommands (Registry& r)
{
    r.add<NotesSet>();
    r.add<NotesPut>();
    r.add<NotesAdd>();
    r.add<NotesDelete>();
    r.add<NotesMap>();
}
}
