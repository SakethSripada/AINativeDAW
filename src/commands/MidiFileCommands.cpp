#include "MidiFileCommands.h"
#include "commands/AudioCommands.h"
#include "commands/TrackCommands.h"
#include "model/Clips.h"
#include "model/MidiFiles.h"
#include "model/Patterns.h"

namespace daw::commands
{
namespace
{
using notation::Ticks;

te::BeatPosition beatOf (Ticks at)      { return te::BeatPosition::fromBeats (notation::toBeats (at)); }

/** The first of each is the song's own; later ones are added where they are in the file. */
void takeTempo (Transaction& t, const midifiles::Content& content, Ticks start)
{
    auto& sequence = t.project.edit().tempoSequence;

    for (auto& change : content.tempos)
    {
        const double tempo = juce::jlimit (te::TempoSetting::minBPM, te::TempoSetting::maxBPM, change.beatsPerMinute);
        if (change.at == 0) sequence.getTempo (0)->setBpm (tempo);
        else                sequence.insertTempo (beatOf (start + change.at), tempo, 1.0f);
    }

    for (auto& change : content.meters)
    {
        const auto text = juce::String (change.top) + "/" + juce::String (change.bottom);
        if (change.at == 0) sequence.getTimeSig (0)->setStringTimeSig (text);
        else if (auto signature = sequence.insertTimeSig (beatOf (start + change.at))) signature->setStringTimeSig (text);
    }

    t.changed ({ Kind::song }, "tempo");
}

Status place (Transaction& t, te::Track& track, const std::string& name, const std::vector<notation::Note>& notes, Ticks start)
{
    Ticks end = 1;
    for (auto& n : notes) end = std::max (end, n.start + n.length);

    const auto bar = t.project.ticksPerBar();
    auto pattern = patterns::create (t.project, track, juce::String (juce::CharPointer_UTF8 (name.c_str())), (end + bar - 1) / bar * bar);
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

    const Ticks start = a.at ? t.project.toTicks (*a.at) : 0;
    if (a.tempo.value_or (clips::all (t.project).empty())) takeTempo (t, *content, start);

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
        if (a.pattern->ref.kind == Kind::pattern) pattern = patterns::find (t.project, a.pattern->ref.number);
        else if (const auto clip = patterns::findPlacement (t.project, a.pattern->ref.number)) pattern = clip->pattern;
        if (! pattern.isValid()) return Error { t.project.exists (a.pattern->ref) ? a.pattern->ref.toString() + " is an audio clip, which has no notes" : "there is no " + a.pattern->ref.toString() };
        content = midifiles::contentOf (t.project, pattern);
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
