#include "MidiFileCommands.h"
#include "commands/AudioCommands.h"
#include "commands/TrackCommands.h"
#include "model/Clips.h"
#include "model/MidiFiles.h"
#include "model/Patterns.h"
#include "model/SongTime.h"

namespace daw::commands
{
namespace
{
using notation::Ticks;

/** What the file says about its meter, in bars of its own. A change within a bar goes to the nearest line. */
notation::BarMap barsIn (const midifiles::Content& content)
{
    notation::BarMap bars;

    for (auto& change : content.meters)
    {
        const auto meter = notation::parseMeter (std::to_string (change.top) + "/" + std::to_string (change.bottom));
        if (! meter) continue;                          // 4/1 and the like can't be written here
        const auto& last = bars.changes().back();
        const int bar = last.bar + (int) ((change.at - last.start + last.meter.bar() / 2) / last.meter.bar());
        auto changes = bars.changes();
        changes.push_back ({ bar, *meter });
        bars = notation::BarMap (std::move (changes));
    }

    return bars;
}

/** Changes that change nothing would only be in the way. */
template <typename Change, typename Value>
void leaveOutRepeats (std::vector<Change>& changes, Value Change::* value)
{
    changes.erase (std::unique (changes.begin(), changes.end(), [&] (auto& a, auto& b) { return a.*value == b.*value; }), changes.end());
}

/** Takes over the file's tempos and meters from the bar where it is put until it ends. What the song has
    before and after that stays. An empty song has them from its start. */
void takeTempo (Transaction& t, const midifiles::Content& content, notation::Position at, bool isSongEmpty)
{
    auto& project = t.project;

    if (! content.meters.empty())
    {
        const auto file = barsIn (content);
        const int first = at.bar + (at.beat != notation::ticksPerBeat ? 1 : 0), end = first + file.barAt (std::max<Ticks> (0, content.length - 1));
        auto changes = project.bars().changes();
        std::erase_if (changes, [=] (auto& c) { return isSongEmpty || (c.bar >= first && c.bar < end); });
        if (isSongEmpty) changes.push_back (file.changes().front());
        for (auto& c : file.changes()) changes.push_back ({ first + c.bar - 1, c.meter });
        std::stable_sort (changes.begin(), changes.end(), [] (auto& a, auto& b) { return a.bar < b.bar; });
        leaveOutRepeats (changes, &notation::BarMap::Change::meter);
        songtime::setMeters (project, notation::BarMap (std::move (changes)));
    }

    if (! content.tempos.empty())
    {
        const auto start = project.toTicks (at), end = start + content.length;
        auto tempos = songtime::temposOf (project.edit());
        std::erase_if (tempos, [=] (auto& c) { return isSongEmpty || (c.at >= start && c.at < end); });
        if (isSongEmpty) tempos.push_back ({ 0, content.tempos.front().beatsPerMinute });
        for (auto& c : content.tempos) tempos.push_back ({ start + c.at, c.beatsPerMinute });
        if (isSongEmpty) leaveOutRepeats (tempos, &songtime::TempoChange::bpm);
        songtime::setTempos (project, std::move (tempos));
    }

    t.changed ({ Kind::song }, "tempo");
}

/** As many whole bars as it takes, which may differ in length. */
Ticks lengthInBars (const notation::BarMap& bars, Ticks start, Ticks length)
{
    const int count = std::max (1, bars.barAt (start + length - 1) - bars.barAt (start));
    const auto whole = bars.addBars (start, count) - start;
    return whole >= length ? whole : bars.addBars (start, count + 1) - start;
}

Status place (Transaction& t, te::Track& track, const std::string& name, const std::vector<notation::Note>& notes, Ticks start)
{
    Ticks end = 1;
    for (auto& n : notes) end = std::max (end, n.start + n.length);

    auto pattern = patterns::create (t.project, track, juce::String (juce::CharPointer_UTF8 (name.c_str())), lengthInBars (t.project.bars(), start, end));
    patterns::setNotes (t.project, pattern, Project::numberOf (track.state), notes);
    t.added ({ Kind::pattern, Project::numberOf (pattern) });

    const auto clip = patterns::place (t.project, pattern, start, (juce::int64) pattern[ids::length]);
    if (! clip) return Error { "the notes have no track to play on" };
    t.added (*clip);
    return Ok {};
}
}

Result<Ok> MidiImport::run (Transaction& t, const Args& a)
{
    const auto file = readFilePath (t, a.file);
    if (! file) return file.error();
    const auto content = midifiles::read (*file);
    if (! content) return content.error();

    te::Track* target = nullptr;

    if (a.track)
    {
        target = t.project.track (a.track->number);
        if (target == nullptr) return Error { "there is no " + Ref (*a.track).toString() };
        if (Project::isGroup (*target)) return Error { Ref (*a.track).toString() + " is a group; notes go on one of its tracks" };
    }

    const auto at = a.at.value_or (notation::Position { 1 });
    const bool isSongEmpty = clips::all (t.project).empty();
    if (a.tempo.value_or (isSongEmpty)) takeTempo (t, *content, at, isSongEmpty);
    const auto start = t.project.toTicks (at);

    if (target != nullptr)
    {
        std::vector<notation::Note> all;
        for (auto& track : content->tracks) all.insert (all.end(), track.notes.begin(), track.notes.end());
        std::sort (all.begin(), all.end());
        const auto status = place (t, *target, file->getFileNameWithoutExtension().toStdString(), all, start);
        return status ? Result<Ok> (Ok {}) : status.error();
    }

    for (auto& part : content->tracks)
    {
        const auto added = TrackAdd::run (t, { part.name, {}, {} });
        if (! added) return added.error();
        if (const auto status = place (t, *t.project.track (added->number), part.name, part.notes, start); ! status) return status.error();
    }

    return Ok {};
}

Result<Ok> MidiExport::run (Transaction& t, const Args& a)
{
    const auto path = juce::String::fromUTF8 (a.file.c_str());
    if (! juce::File::isAbsolutePath (path)) return Error { "write the whole path, starting at the root" };
    const auto file = juce::File (path).withFileExtension (midifiles::isMidiFile (juce::File (path)) ? juce::File (path).getFileExtension() : ".mid");

    // Only a person may write anywhere, and write over what is there.
    if (t.mayUseFile)
    {
        if (! t.mayWriteFile || ! t.mayWriteFile (file)) return Error { "agents may not write files there; the user can allow a folder in Settings, under Agents" };
        if (file.exists()) return Error { file.getFullPathName().toStdString() + " exists already; agents can't replace files" };
    }

    midifiles::Content content;

    if (a.pattern)
    {
        juce::ValueTree pattern;
        Ticks where = 0;
        if (a.pattern->ref.kind == Kind::pattern) pattern = patterns::find (t.project, a.pattern->ref.number);
        else if (const auto clip = patterns::findPlacement (t.project, a.pattern->ref.number)) { pattern = clip->pattern; where = clip->start; }
        if (! pattern.isValid()) return Error { t.project.exists (a.pattern->ref) ? a.pattern->ref.toString() + " is an audio clip, which has no notes" : "there is no " + a.pattern->ref.toString() };
        if (a.pattern->ref.kind == Kind::pattern) where = patterns::firstUse (t.project, pattern);
        content = midifiles::contentOf (t.project, pattern, where);
    }
    else
    {
        content = midifiles::contentOf (t.project, a.played);
    }

    if (content.tracks.empty()) return Error { "there are no notes to write" };
    t.whenDone ([=] { return midifiles::write (file, content); });
    t.notice ("writes " + file.getFullPathName().toStdString());
    return Ok {};
}

void addMidiFileCommands (Registry& r)
{
    r.add<MidiImport>();
    r.add<MidiExport>();
}
}
