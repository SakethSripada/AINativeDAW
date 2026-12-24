#include "Takes.h"
#include "commands/PatternCommands.h"
#include "model/ClipTakes.h"
#include "model/Patterns.h"
#include "model/SongTime.h"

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

/** The time in the clip's pattern. */
notation::Note inPattern (notation::Note note, const patterns::Placement& clip)
{
    note.start = (note.start - clip.start + clip.offset) % (Ticks) (juce::int64) clip.pattern[ids::length];
    return note;
}

std::vector<notation::Note> allNotes (const NoteTake& take)
{
    std::vector<notation::Note> notes;
    for (auto& round : take.rounds) notes.insert (notes.end(), round.begin(), round.end());
    std::sort (notes.begin(), notes.end());
    return notes;
}

Ref overdub (Transaction& t, const patterns::Placement& clip, const NoteTake& take)
{
    auto notes = patterns::notesIn (t.project, clip.pattern)[take.track];
    const auto before = notes.size();

    for (auto note : allNotes (take))
    {
        note = inPattern (note, clip);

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

/** Each round becomes a pattern that the clip can play instead. The other tracks of a group keep their notes in all of them. */
Result<Ref> addNoteTakes (Transaction& t, const patterns::Placement& placed, const NoteTake& take, std::size_t firstRound)
{
    const auto clip = clips::find (t.project, placed.number);
    auto numbers = takes::patternsOf (t.project, clip);

    for (auto i = firstRound; i < take.rounds.size(); ++i)
    {
        auto notes = take.rounds[i];
        for (auto& note : notes) note = inPattern (note, placed);
        std::sort (notes.begin(), notes.end());

        const auto pattern = patterns::duplicate (t.project, placed.pattern);
        patterns::setNotes (t.project, pattern, take.track, notes);
        numbers.push_back (Project::numberOf (pattern));
        t.added ({ Kind::pattern, numbers.back() });
    }

    const Ref ref { Kind::clip, placed.number };
    const auto before = takes::choiceOf (t.project, clip);
    takes::setPatterns (t.project, clip, numbers);
    if (const auto chosen = takes::choose (t.project, clips::find (t.project, placed.number), (int) numbers.size()); ! chosen) return chosen.error();
    t.changed (ref, "take", std::to_string (before.chosen), std::to_string (numbers.size()));
    return ref;
}

Result<Ref> newClip (Transaction& t, const NoteTake& take)
{
    const auto map = t.project.bars();
    const auto bar = t.project.ticksPerBar();
    const auto start = map.snapDown (take.start, bar);
    auto end = take.isLoop ? take.end : map.next (start, bar);
    notation::ChannelNotes notes;

    for (auto note : allNotes (take))
    {
        // A note that is let go a little after the bar line doesn't make the pattern a bar longer.
        const auto lastUse = std::max (note.start + 1, note.start + note.length - notation::ticksPerBeat / 2);
        if (! take.isLoop) end = std::max (end, map.snapUp (lastUse, bar));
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

Result<Ref> addNotes (Transaction& t, const NoteTake& take, bool keepsApart)
{
    const auto around = clipAround (t.project, take);
    if (around) return keepsApart ? addNoteTakes (t, *around, take, 0) : Result<Ref> (overdub (t, *around, take));
    if (! keepsApart || take.rounds.size() == 1) return newClip (t, take);

    auto first = take;
    first.rounds.resize (1);
    const auto clip = newClip (t, first);
    return clip ? addNoteTakes (t, *patterns::findPlacement (t.project, clip->number), take, 1) : clip;
}

//==============================================================================
/** What the clips under a recording leave over. Less than this isn't worth a clip: people never stop
    twice at the same moment, and the end of an old take would be heard after each new one. */
constexpr Ticks shortestStart = notation::ticksPerBeat / 16, shortestEnd = notation::ticksPerBeat;

/** Less than this of a clip under the recording's edge is cut off, but is no take of that place. */
constexpr Ticks shortestTake = notation::ticksPerBeat / 4;

/** Adds a take, unless the same recording is there already because its clip had been cut. */
void addTake (const te::Edit& edit, std::vector<takes::Take>& list, const takes::Take& take)
{
    for (auto& known : list)
        if (takes::isSameRecording (edit, known, take))
        {
            if (take.place.length > known.place.length) known = take;
            return;
        }

    list.push_back (take);
}

/** Leaves of a clip only what lies outside this part of the song. */
Status cutOut (Transaction& t, const clips::Clip& clip, Ticks start, Ticks end)
{
    const Ref ref { Kind::clip, clip.number };
    const bool keepsStart = start - clip.start >= shortestStart, keepsEnd = clip.end() - end >= shortestEnd;

    if (! keepsStart && ! keepsEnd)
    {
        t.removed (ref);
        clips::remove (t.project, clip);
        return Ok {};
    }

    if (keepsStart && keepsEnd)
    {
        const auto rest = clips::copy (t.project, clip, clip.start);
        if (! rest) return Error { ref.toString() + " can't be cut" };
        clips::trim (t.project, clips::find (t.project, rest->number), end, clip.end());
        clips::find (t.project, rest->number).audio->setFadeIn ({});
        t.added (*rest);
    }

    clips::trim (t.project, clip, keepsStart ? clip.start : end, keepsStart ? start : clip.end());
    auto& audio = *clips::find (t.project, clip.number).audio;
    if (keepsStart) audio.setFadeOut ({}); else audio.setFadeIn ({});
    t.changed (ref, keepsStart ? "len" : "start");
    return Ok {};
}

Result<Ref> newClip (Transaction& t, const AudioTake& recorded)
{
    const auto& edit = t.project.edit();
    auto* track = dynamic_cast<te::AudioTrack*> (t.project.track (recorded.track));
    if (track == nullptr) return Error { "the track that was recorded is gone; its sound is in " + recorded.rounds.back().file.getFullPathName().toStdString() };

    std::vector<clips::Clip> under;
    for (auto& clip : clips::all (t.project)) if (clip.audio != nullptr && clip.audio->getClipTrack() == track) under.push_back (clip);

    // The newest round plays, unless it was only just begun.
    const auto lengthOf = [] (const AudioTake::Round& r) { return r.end - r.start; };
    const auto longest = lengthOf (*std::ranges::max_element (recorded.rounds, {}, lengthOf));
    auto playing = recorded.rounds.size() - 1;
    while (lengthOf (recorded.rounds[playing]) < longest * 9 / 10) --playing;
    const auto& round = recorded.rounds[playing];

    // Should the clip be told to follow the song's tempo later, it starts from this one.
    audioclips::Reading reading;
    reading.fileTempo = songtime::tempoAt (edit, round.start);

    auto* clip = audioclips::add (t.project, *track, round.file, track->getName(), round.start, lengthOf (round), reading);
    if (clip == nullptr) return Error { "the recording could not be read: " + round.file.getFullPathName().toStdString() };
    const Ref ref { Kind::clip, Project::numberOf (clip->state) };
    t.added (ref);

    const auto added = clips::find (t.project, ref.number);
    std::vector<takes::Take> list;

    for (auto& old : under)
    {
        const auto overlap = std::min (old.end(), added.end()) - std::max (old.start, added.start);
        if (overlap <= 0) continue;
        if (overlap >= shortestTake || overlap == old.length) for (auto& take : takes::all (*old.audio)) addTake (edit, list, take);
        if (const auto cut = cutOut (t, old, added.start, added.end()); ! cut) return cut.error();
    }

    const auto earlier = list.size();
    const auto itself = takes::all (*clip).front();

    for (auto& r : recorded.rounds)
    {
        auto take = itself;
        take.clip = itself.clip.createCopy();
        take.clip.setProperty (te::IDs::source, r.file.getFullPathName(), nullptr);
        take.start = r.start;
        take.place.length = lengthOf (r);
        take.seconds = te::AudioFile (edit.engine, r.file).getLength();
        take.place.lastSecond = std::min (take.seconds, audioclips::Timing (edit, r.start, take.place.reading, take.seconds).secondsAt (r.end));
        list.push_back (take);
    }

    if (list.size() > 1) takes::set (t.project, *clip, list, (int) (earlier + playing) + 1);
    return ref;
}
}

Result<std::vector<Ref>> add (Transaction& t, const Takes& recorded)
{
    std::vector<Ref> clips;

    for (auto& take : recorded.notes)
    {
        const auto clip = addNotes (t, take, recorded.keepsNotesApart);
        if (! clip) return clip.error();
        clips.push_back (*clip);
    }

    for (auto& take : recorded.audio)
    {
        const auto clip = newClip (t, take);
        if (! clip) return clip.error();
        clips.push_back (*clip);
    }

    return clips;
}
}
