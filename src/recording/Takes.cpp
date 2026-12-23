#include "Takes.h"
#include "commands/PatternCommands.h"
#include "model/AudioClips.h"
#include "model/Patterns.h"

namespace daw::recording
{
namespace
{
using namespace commands;

/** The clip on this track that covers all that was recorded, if there is exactly one. */
std::optional<patterns::Placement> clipAround (const Project& project, const NoteTake& take)
{
    std::optional<patterns::Placement> found;

    for (auto& placement : patterns::placements (project))
    {
        const bool isHere = std::any_of (placement.clips.begin(), placement.clips.end(), [&] (te::MidiClip* clip)
        {
            return clip->getTrack() != nullptr && Project::numberOf (clip->getTrack()->state) == take.track;
        });

        if (! isHere || placement.start > take.start || placement.start + placement.length < take.end) continue;
        if (found) return std::nullopt;
        found = placement;
    }

    return found;
}

Ref overdub (Transaction& t, const patterns::Placement& clip, const NoteTake& take)
{
    const auto length = (Ticks) (juce::int64) clip.pattern[ids::length];
    auto notes = patterns::notesIn (t.project, clip.pattern)[take.track];
    const auto before = notes.size();

    for (auto note : take.notes)
    {
        note.start = (note.start - clip.start + clip.offset) % length;

        // The same key at the same moment, as when a loop is played again.
        const auto same = std::find_if (notes.begin(), notes.end(), [&] (auto& n) { return n.start == note.start && n.pitch == note.pitch; });
        if (same != notes.end()) *same = note;
        else notes.push_back (note);
    }

    std::sort (notes.begin(), notes.end());
    patterns::setNotes (t.project, clip.pattern, take.track, notes);
    t.changed ({ Kind::pattern, Project::numberOf (clip.pattern) }, "notes", std::to_string (before) + " notes", std::to_string (notes.size()) + " notes");
    return { Kind::clip, clip.number };
}

Result<Ref> newClip (Transaction& t, const NoteTake& take)
{
    const auto bar = t.project.ticksPerBar();
    const auto start = take.start / bar * bar;
    auto end = take.isLoop ? take.end : start + bar;
    notation::ChannelNotes notes;

    for (auto note : take.notes)
    {
        // A note that is let go a little after the bar line doesn't make the pattern a bar longer.
        const auto lastUse = std::max (note.start + 1, note.start + note.length - notation::ticksPerBeat / 2);
        if (! take.isLoop) end = std::max (end, start + (lastUse - start + bar - 1) / bar * bar);
        note.start -= start;
        notes[take.track].push_back (note);
    }

    const std::optional<Beats> length { Beats { end - start } };
    const auto pattern = PatternAdd::run (t, { .track = TrackRef { take.track }, .len = length, .notes = commands::Notes { {}, notes }, .name = {} });
    if (! pattern) return pattern.error();

    const auto clip = ClipPlace::run (t, { .pattern = *pattern, .at = t.project.toPosition (start), .len = length, .offset = {} });
    if (! clip) return clip.error();
    return Ref (*clip);
}

Result<Ref> newClip (Transaction& t, const AudioTake& take)
{
    auto* track = dynamic_cast<te::AudioTrack*> (t.project.track (take.track));
    if (track == nullptr) return Error { "the track that was recorded is gone; its sound is in " + take.files.back().getFullPathName().toStdString() };

    // Should the clip be told to follow the song's tempo later, it starts from this one.
    audioclips::Reading reading;
    reading.fileTempo = track->edit.tempoSequence.getBpmAt (track->edit.tempoSequence.toTime (te::BeatPosition::fromBeats (notation::toBeats (take.start))));

    const auto* clip = audioclips::add (t.project, *track, take.files.back(), track->getName(), take.start, take.length, reading);
    if (clip == nullptr) return Error { "the recording could not be read: " + take.files.back().getFullPathName().toStdString() };

    const Ref ref { Kind::clip, Project::numberOf (clip->state) };
    t.added (ref);
    return ref;
}
}

Result<std::vector<Ref>> add (Transaction& t, const Takes& takes)
{
    std::vector<Ref> clips;

    for (auto& take : takes.notes)
    {
        if (const auto around = clipAround (t.project, take)) { clips.push_back (overdub (t, *around, take)); continue; }
        const auto clip = newClip (t, take);
        if (! clip) return clip.error();
        clips.push_back (*clip);
    }

    for (auto& take : takes.audio)
    {
        const auto clip = newClip (t, take);
        if (! clip) return clip.error();
        clips.push_back (*clip);
    }

    return clips;
}
}
