#include "MidiFileCommands.h"
#include "base/Text.h"
#include "commands/AudioCommands.h"
#include "commands/SongCommands.h"
#include "commands/TrackCommands.h"
#include "model/Clips.h"
#include "model/MidiFiles.h"
#include "model/Patterns.h"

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

/** As many whole bars as it takes, which may differ in length. */
Ticks lengthInBars (const notation::BarMap& bars, Ticks start, Ticks length)
{
    const int count = std::max (1, bars.barAt (start + length - 1) - bars.barAt (start));
    const auto whole = bars.addBars (start, count) - start;
    return whole >= length ? whole : bars.addBars (start, count + 1) - start;
}

/** Takes over the file's tempos and meters from the bar where it is put until it ends. What the song has
    before and after that stays. An empty song has them from its start. */
Status takeTempo (Transaction& t, const midifiles::Content& content, notation::Position at, bool isSongEmpty)
{
    auto& project = t.project;

    if (! content.meters.empty())
    {
        const auto file = barsIn (content);
        const int first = at.bar + (at.beat != notation::ticksPerBeat ? 1 : 0), end = first + file.barAt (std::max<Ticks> (0, content.length - 1));
        auto changes = project.bars().changes();
        const auto after = std::ranges::upper_bound (changes, end, {}, &notation::BarMap::Change::bar) - 1;
        const notation::BarMap::Change goesOn { end, after->meter };
        std::erase_if (changes, [=] (auto& c) { return isSongEmpty || (c.bar >= first && c.bar < end); });
        if (isSongEmpty) changes.push_back (file.changes().front());
        for (auto& c : file.changes())
            if (const int bar = first + c.bar - 1; isSongEmpty || bar < end) changes.push_back ({ bar, c.meter });
        if (! isSongEmpty && std::ranges::none_of (changes, [=] (auto& c) { return c.bar == end; })) changes.push_back (goesOn);
        std::stable_sort (changes.begin(), changes.end(), [] (auto& a, auto& b) { return a.bar < b.bar; });
        changes.erase (std::unique (changes.begin(), changes.end(), [] (auto& a, auto& b) { return a.meter == b.meter; }), changes.end());
        songtime::setMeters (project, notation::BarMap (std::move (changes)));
    }

    if (! content.tempos.empty())
    {
        const auto start = project.toTicks (at), end = start + lengthInBars (project.bars(), start, content.length);
        auto tempos = songtime::temposOf (project.edit());

        if (! isSongEmpty)
        {
            noticeRemoved (t, tempos, std::max<Ticks> (1, start), end);
            songtime::cutAt (tempos, start);
            songtime::cutAt (tempos, end);
        }

        std::erase_if (tempos, [=] (auto& c) { return isSongEmpty || (c.at >= start && c.at < end); });
        if (isSongEmpty) tempos.push_back ({ 0, content.tempos.front().beatsPerMinute });
        for (auto& c : content.tempos)
            if (isSongEmpty || start + c.at < end) tempos.push_back ({ start + c.at, c.beatsPerMinute });
        std::ranges::stable_sort (tempos, {}, &songtime::TempoChange::at);
        tempos.erase (std::unique (tempos.begin(), tempos.end(), [] (auto& a, auto& b) { return a.bpm == b.bpm && ! a.glides && ! b.glides; }), tempos.end());
        if (auto status = songtime::setTempos (project, std::move (tempos)); ! status) return status;
    }

    t.changed ({ Kind::song }, "tempo");
    return Ok {};
}

/** What the file says about tempo and meter where the song goes differently, or nothing. */
std::string timeLeftOut (const Project& project, const midifiles::Content& content, Ticks start)
{
    std::string text;
    const auto add = [&] (const std::string& value) { text += (text.empty() ? "" : " ") + value; };
    const auto countMore = [&] (std::size_t size) { if (size > 1) add ("and " + std::to_string (size - 1) + (size > 2 ? " more changes" : " more change")); };
    const auto& tempos = content.tempos;
    const auto file = barsIn (content);
    const auto& meters = file.changes();

    if (tempos.size() > 1 || (! tempos.empty() && std::abs (tempos.front().beatsPerMinute - songtime::tempoAt (project.edit(), start)) > 0.01))
    {
        add (printNumber (std::round (tempos.front().beatsPerMinute * 100.0) / 100.0, Unit::beatsPerMinute));
        countMore (tempos.size());
    }

    if (! content.meters.empty() && (meters.size() > 1 || meters.front().meter != project.bars().at (start).meter))
    {
        add (meters.front().meter.toString());
        countMore (meters.size());
    }

    return text;
}

Result<Ref> place (Transaction& t, te::Track& track, const std::string& name, const std::vector<notation::Note>& notes, Ticks start)
{
    Ticks end = 1;
    for (auto& n : notes) end = std::max (end, n.start + n.length);

    auto pattern = patterns::create (t.project, track, juce::String (juce::CharPointer_UTF8 (name.c_str())), lengthInBars (t.project.bars(), start, end));
    patterns::setNotes (t.project, pattern, Project::numberOf (track.state), notes);
    t.added ({ Kind::pattern, Project::numberOf (pattern) });

    const auto clip = patterns::place (t.project, pattern, start, (juce::int64) pattern[ids::length]);
    if (! clip) return Error { "the notes have no track to play on" };
    t.added (*clip);
    return *clip;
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
    const bool takesTempo = a.tempo.value_or (isSongEmpty);
    if (takesTempo)
        if (const auto taken = takeTempo (t, *content, at, isSongEmpty); ! taken) return taken.error();
    const auto start = t.project.toTicks (at);

    if (! takesTempo)
        if (const auto left = timeLeftOut (t.project, *content, start); ! left.empty()) t.notice ("the file's " + left + " is left out; tempo=on takes the tempo and meter too");

    if (target != nullptr)
    {
        std::vector<notation::Note> all;
        for (auto& track : content->tracks) all.insert (all.end(), track.notes.begin(), track.notes.end());
        std::sort (all.begin(), all.end());
        const auto clip = place (t, *target, file->getFileNameWithoutExtension().toStdString(), all, start);
        if (! clip) return clip.error();
        t.notice (clip->toString() + " on " + Ref (*a.track).toString() + " has " + std::to_string (all.size()) + " notes");
        return Ok {};
    }

    std::string made;

    for (auto& part : content->tracks)
    {
        const auto added = TrackAdd::run (t, { part.name, {}, {} });
        if (! added) return added.error();
        const auto clip = place (t, *t.project.track (added->number), part.name, part.notes, start);
        if (! clip) return clip.error();
        made += (made.empty() ? "" : ", ") + Ref (*added).toString() + " " + quoteText (part.name) + " with " + clip->toString();
    }

    t.notice (made + "; add an instrument to hear " + (content->tracks.size() > 1 ? "them" : "it"));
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
