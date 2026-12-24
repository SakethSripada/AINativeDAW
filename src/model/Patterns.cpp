#include "Patterns.h"
#include "FingerChannels.h"
#include "model/Feel.h"
#include "model/NoteExpression.h"
#include "model/SongTime.h"
#include <set>
#include <unordered_map>

namespace daw::patterns
{
namespace
{
using notation::Note;
using notation::toBeats;

te::BeatDuration durationOf (Ticks t)      { return te::BeatDuration::fromBeats (toBeats (t)); }

Ticks ticksIn (const juce::ValueTree& tree, const juce::Identifier& property)
{
    return (juce::int64) tree[property];
}

juce::ValueTree laneFor (const juce::ValueTree& pattern, te::EditItemID track)
{
    return pattern.getChildWithProperty (ids::channel, track.toVar());
}

juce::ValueTree toTree (const Note& n)
{
    juce::ValueTree tree (ids::note);
    tree.setProperty (ids::start, (juce::int64) n.start, nullptr);
    tree.setProperty (ids::length, (juce::int64) n.length, nullptr);
    tree.setProperty (ids::pitch, n.pitch, nullptr);
    tree.setProperty (ids::velocity, n.velocity, nullptr);

    // Rarely used, so stored only when they differ from the default.
    if (n.slide)            tree.setProperty (ids::slide, true, nullptr);
    if (n.chance != 100)    tree.setProperty (ids::chance, n.chance, nullptr);
    if (n.mute)             tree.setProperty (ids::mute, true, nullptr);
    if (n.pan != 0)         tree.setProperty (ids::pan, n.pan, nullptr);
    if (n.fine != 0)        tree.setProperty (ids::fine, n.fine, nullptr);
    if (n.release != 64)    tree.setProperty (ids::release, n.release, nullptr);
    return tree;
}

Note toNote (const juce::ValueTree& tree)
{
    Note n;
    n.start = ticksIn (tree, ids::start);
    n.length = ticksIn (tree, ids::length);
    n.pitch = tree[ids::pitch];
    n.velocity = tree[ids::velocity];
    n.slide = tree[ids::slide];
    n.chance = tree.getProperty (ids::chance, 100);
    n.mute = tree[ids::mute];
    n.pan = tree[ids::pan];
    n.fine = tree[ids::fine];
    n.release = tree.getProperty (ids::release, 64);
    return n;
}

bool addClip (te::AudioTrack& track, const juce::ValueTree& pattern, int number, Ticks start, Ticks length, Ticks offset, bool mute)
{
    auto& edit = track.edit;
    auto clip = track.insertMIDIClip (pattern[ids::name].toString(), songtime::toTimeRange (edit, start, length), nullptr);

    if (clip == nullptr)
        return false;

    auto* undo = &edit.getUndoManager();
    clip->state.setProperty (ids::ref, number, undo);
    clip->state.setProperty (ids::patternRef, Project::numberOf (pattern), undo);
    clip->setUsesProxy (false);     // a proxied clip would ask for its events in seconds and unlooped
    clip->setLoopRangeBeats ({ te::BeatPosition(), durationOf (ticksIn (pattern, ids::length)) });

    if (offset != 0)
        clip->setOffset (songtime::offsetTime (edit, clip->getPosition().getStart(), toBeats (offset)));

    if (mute)
        clip->setMuted (true);

    return true;
}

template <class Function>
void forEachClip (const Project& project, Function&& use)
{
    for (auto* track : te::getAudioTracks (project.edit()))
        for (auto* clip : track->getClips())
            if (auto* midi = dynamic_cast<te::MidiClip*> (clip); midi != nullptr && isPlacement (*midi))
                use (*midi, Project::numberOf (midi->state));
}

/** Adds one lane's clip to the placement that it is part of. */
void addTo (Placement& p, const Project& project, te::MidiClip& clip, int number)
{
    if (p.clips.empty())
    {
        p.number = number;
        p.pattern = find (project, clip.state[ids::patternRef]);
        p.start = notation::fromBeats (clip.getStartBeat().inBeats());
        p.length = notation::fromBeats (clip.getEndBeat().inBeats()) - p.start;
        p.offset = notation::fromBeats (clip.getOffsetInBeats().inBeats());
        p.mute = clip.isMuted();
    }

    p.clips.push_back (&clip);
}

/** A track that joins a pattern after it was placed needs a clip in every existing placement. */
juce::ValueTree addLane (Project& project, juce::ValueTree pattern, te::AudioTrack& track)
{
    juce::ValueTree lane (ids::lane);
    lane.setProperty (ids::channel, track.itemID.toVar(), nullptr);
    pattern.appendChild (lane, &project.undo());

    for (auto& p : placements (project, Project::numberOf (pattern)))
        addClip (track, pattern, p.number, p.start, p.length, p.offset, p.mute);

    return lane;
}

/** When a note sounds, in ticks from the start of the pattern. Swing never moves it out of the pattern. */
struct PlayedNote
{
    PlayedNote (const Note& n, const notation::Groove& feel, Ticks patternLength)
        : start (std::clamp (feel.played (n.start), 0.0, (double) patternLength - 1.0)),
          end (std::clamp (feel.played (std::min (patternLength, n.start + n.length)), start + 1.0, (double) patternLength)),
          velocity (feel.velocity (n.start, n.velocity))
    {
        // The end of the pattern stays where it is, whatever the groove does to the next round's first step.
        if (n.start + n.length >= patternLength) end = (double) patternLength;
    }

    double start, end;
    int velocity;
};

/** The clip that decides which notes with a chance play in this one. */
int chanceClipOf (const juce::ValueTree& clip)      { return clip.getProperty (ids::chanceClip, Project::numberOf (clip)); }

/** The place that decides whether a note plays. In a pattern that was lengthened by repeating it, that is the one
    which the note was copied from, through every length that the pattern had. */
Ticks chancePlaceOf (const Note& note, const juce::ValueTree& pattern)
{
    auto place = note.start;
    for (auto& length : juce::StringArray::fromTokens (pattern[ids::chanceLength].toString(), false))
        if (const Ticks every = length.getLargeIntValue(); every > 0) place %= every;
    return place;
}

/** Whether a note with a chance plays. Fixed per clip, so playback and export agree. */
bool plays (const Note& note, const juce::ValueTree& pattern, int clipNumber)
{
    if (note.chance >= 100)
        return true;

    auto hash = (std::uint64_t) chancePlaceOf (note, pattern) * 0x9e3779b97f4a7c15ull + (std::uint64_t) (note.pitch * 128 + clipNumber * 65537);
    hash = (hash ^ (hash >> 30)) * 0xbf58476d1ce4e5b9ull;
    hash = (hash ^ (hash >> 27)) * 0x94d049bb133111ebull;
    return (int) ((hash >> 32) % 100) < note.chance;
}
}

//==============================================================================
juce::ValueTree create (Project& project, te::Track& owner, const juce::String& name, Ticks length)
{
    juce::ValueTree pattern (ids::pattern);
    project.assignRef (pattern, Kind::pattern);
    pattern.setProperty (ids::name, name, nullptr);
    pattern.setProperty (ids::owner, owner.itemID.toVar(), nullptr);
    pattern.setProperty (ids::length, (juce::int64) length, nullptr);

    for (auto* track : Project::channelsOf (owner))
    {
        juce::ValueTree lane (ids::lane);
        lane.setProperty (ids::channel, track->itemID.toVar(), nullptr);
        pattern.appendChild (lane, nullptr);
    }

    project.edit().state.getChildWithName (ids::patterns).appendChild (pattern, &project.undo());
    return pattern;
}

juce::ValueTree find (const Project& project, int number)
{
    return project.edit().state.getChildWithName (ids::patterns).getChildWithProperty (ids::ref, number);
}

std::vector<juce::ValueTree> all (const Project& project)
{
    const auto list = project.edit().state.getChildWithName (ids::patterns);
    return { list.begin(), list.end() };
}

te::Track* ownerOf (const Project& project, const juce::ValueTree& pattern)
{
    return te::findTrackForID (project.edit(), te::EditItemID::fromVar (pattern[ids::owner]));
}

void setOwner (Project& project, juce::ValueTree pattern, te::AudioTrack& track)
{
    pattern.setProperty (ids::owner, track.itemID.toVar(), &project.undo());
    for (auto lane : pattern) lane.setProperty (ids::channel, track.itemID.toVar(), &project.undo());
}

void giveToGroup (Project& project, juce::ValueTree pattern, te::Track& group)
{
    pattern.setProperty (ids::owner, group.itemID.toVar(), &project.undo());
}

void setLength (Project& project, juce::ValueTree pattern, Ticks length)
{
    pattern.setProperty (ids::length, (juce::int64) length, &project.undo());

    for (auto& p : placements (project, Project::numberOf (pattern)))
        for (auto* clip : p.clips)
            clip->setLoopRangeBeats ({ te::BeatPosition(), durationOf (length) });
}

void repeatTo (Project& project, juce::ValueTree pattern, Ticks length)
{
    const auto before = ticksIn (pattern, ids::length);
    if (before <= 0 || length <= before) return;
    auto* undo = &project.undo();

    for (auto lane : pattern)
    {
        for (int i = lane.getNumChildren(); --i >= 0;)
        {
            auto tree = lane.getChild (i);
            const auto note = toNote (tree);
            if (note.start >= before)                       lane.removeChild (i, undo);
            else if (note.start + note.length > before)     tree.setProperty (ids::length, (juce::int64) (before - note.start), undo);
        }

        for (int i = 0, count = lane.getNumChildren(); i < count; ++i)
            for (auto note = toNote (lane.getChild (i)); (note.start += before) < length;)
                lane.appendChild (toTree (note), undo);
    }

    // Nothing starts later than this any more, so longer lengths from before say nothing, nor does a multiple of the last one.
    auto lengths = juce::StringArray::fromTokens (pattern[ids::chanceLength].toString(), false);
    while (! lengths.isEmpty() && lengths[0].getLargeIntValue() >= before) lengths.remove (0);
    if (lengths.isEmpty() || before % lengths[0].getLargeIntValue() != 0) lengths.insert (0, juce::String ((juce::int64) before));
    pattern.setProperty (ids::chanceLength, lengths.joinIntoString (" "), undo);
    setLength (project, pattern, length);
}

juce::ValueTree duplicate (Project& project, const juce::ValueTree& source)
{
    auto copy = source.createCopy();
    project.assignRef (copy, Kind::pattern);

    // "Beat A" becomes "Beat A 2", then "Beat A 3".
    auto stem = source[ids::name].toString();
    if (stem.containsChar (' ') && stem.fromLastOccurrenceOf (" ", false, false).containsOnly ("0123456789"))
        stem = stem.upToLastOccurrenceOf (" ", false, false);

    juce::StringArray names;
    for (auto& p : all (project)) names.add (p[ids::name].toString());
    int suffix = 2;
    while (names.contains (stem + " " + juce::String (suffix))) ++suffix;

    copy.setProperty (ids::name, stem + " " + juce::String (suffix), nullptr);
    source.getParent().addChild (copy, source.getParent().indexOf (source) + 1, &project.undo());
    return copy;
}

void remove (Project& project, juce::ValueTree pattern)
{
    for (auto& p : placements (project, Project::numberOf (pattern)))
        removePlacement (project, p);

    pattern.getParent().removeChild (pattern, &project.undo());
}

//==============================================================================
notation::ChannelNotes notesIn (const Project& project, const juce::ValueTree& pattern)
{
    notation::ChannelNotes result;

    for (const auto& lane : pattern)
    {
        auto* track = te::findTrackForID (project.edit(), te::EditItemID::fromVar (lane[ids::channel]));
        if (track == nullptr) continue;
        auto& notes = result[Project::numberOf (track->state)];
        for (const auto& note : lane) notes.push_back (toNote (note));
        std::sort (notes.begin(), notes.end());
    }

    return result;
}

void setNotes (Project& project, juce::ValueTree pattern, int trackNumber, const std::vector<Note>& notes)
{
    auto* track = dynamic_cast<te::AudioTrack*> (project.track (trackNumber));
    if (track == nullptr) return;

    auto lane = laneFor (pattern, track->itemID);
    if (! lane.isValid()) lane = addLane (project, pattern, *track);

    std::multiset<Note> missing (notes.begin(), notes.end());

    for (int i = lane.getNumChildren(); --i >= 0;)
    {
        if (const auto match = missing.find (toNote (lane.getChild (i))); match != missing.end())
            missing.erase (match);
        else
            lane.removeChild (i, &project.undo());
    }

    for (auto& note : missing)
        lane.appendChild (toTree (note), &project.undo());
}

std::vector<notation::Lane> lanesOf (const Project& project, const juce::ValueTree& pattern)
{
    std::vector<notation::Lane> lanes;

    const auto add = [&] (te::Track* track)
    {
        const auto number = track != nullptr ? Project::numberOf (track->state) : 0;
        const bool known = std::any_of (lanes.begin(), lanes.end(), [&] (auto& l) { return l.channel == number; });
        if (number != 0 && ! known) lanes.push_back ({ track->getName().toStdString(), number, Project::rootPitch (*track) });
    };

    // A track moved out of the group keeps the notes it had here, so the lanes come first.
    for (const auto& lane : pattern)
        add (te::findTrackForID (project.edit(), te::EditItemID::fromVar (lane[ids::channel])));

    if (auto* owner = ownerOf (project, pattern))
        for (auto* track : Project::channelsOf (*owner))
            add (track);

    return lanes;
}

//==============================================================================
std::optional<Ref> place (Project& project, const juce::ValueTree& pattern, Ticks start, Ticks length, Ticks offset)
{
    juce::ValueTree numberHolder ("clip");
    const auto ref = project.assignRef (numberHolder, Kind::clip);
    bool placed = false;

    for (const auto& lane : pattern)
        if (auto* track = dynamic_cast<te::AudioTrack*> (te::findTrackForID (project.edit(), te::EditItemID::fromVar (lane[ids::channel]))))
            placed = addClip (*track, pattern, ref.number, start, length, offset, false) || placed;

    return placed ? std::optional (ref) : std::nullopt;
}

std::vector<Placement> placements (const Project& project, int patternNumber)
{
    std::unordered_map<int, Placement> found;

    forEachClip (project, [&] (te::MidiClip& clip, int number)
    {
        if (patternNumber == 0 || (int) clip.state[ids::patternRef] == patternNumber)
            addTo (found[number], project, clip, number);
    });

    std::vector<Placement> result;
    result.reserve (found.size());
    for (auto& [number, p] : found) result.push_back (std::move (p));
    std::sort (result.begin(), result.end(), [] (auto& a, auto& b) { return std::pair (a.start, a.number) < std::pair (b.start, b.number); });
    return result;
}

Ticks firstUse (const Project& project, const juce::ValueTree& pattern)
{
    const auto placed = placements (project, Project::numberOf (pattern));
    return placed.empty() ? 0 : placed.front().start;
}

Ticks ticksPerBar (const Project& project, const juce::ValueTree& pattern)
{
    const auto bars = project.bars();
    if (bars.changes().size() == 1) return project.ticksPerBar();
    return bars.at (firstUse (project, pattern)).meter.bar();
}

std::vector<Placement> findPlacements (const Project& project, const std::vector<int>& numbers)
{
    std::vector<Placement> result (numbers.size());

    for (std::size_t i = 0; i < numbers.size(); ++i)
        for (auto* clip : project.clipsNumbered (numbers[i]))
            if (auto* midi = dynamic_cast<te::MidiClip*> (clip); midi != nullptr && isPlacement (*midi))
                addTo (result[i], project, *midi, numbers[i]);

    return result;
}

std::optional<Placement> findPlacement (const Project& project, int number)
{
    auto found = findPlacements (project, { number });
    if (found.front().clips.empty()) return {};
    return std::move (found.front());
}

void setPosition (Project& project, const Placement& p, Ticks start, Ticks length, Ticks offset)
{
    const auto range = songtime::toTimeRange (project.edit(), start, length);

    for (auto* clip : p.clips)
        clip->setPosition ({ range, songtime::offsetTime (project.edit(), range.getStart(), toBeats (offset)) });
}

void setMute (Project& project, const Placement& p, bool mute)
{
    for (auto* clip : p.clips)
        clip->state.setProperty (te::IDs::mute, mute, &project.undo());
}

void removePlacement (Project&, const Placement& p)
{
    for (auto* clip : p.clips)
        clip->removeFromParent();
}

void sharesChances (Project& project, const Placement& p, const Placement& other)
{
    if (! p.clips.empty() && ! other.clips.empty())
        for (auto* clip : p.clips) clip->state.setProperty (ids::chanceClip, chanceClipOf (other.clips.front()->state), &project.undo());
}

void setPattern (Project& project, const Placement& p, const juce::ValueTree& pattern)
{
    for (auto* clip : p.clips)
    {
        // The new one takes the place of the old among the takes, so that a copy of its own stays one of them.
        if (clip->state.hasProperty (ids::takePatterns))
        {
            auto takes = juce::StringArray::fromTokens (clip->state[ids::takePatterns].toString(), false);
            const auto before = clip->state[ids::patternRef].toString(), after = juce::String (Project::numberOf (pattern));
            if (takes.contains (after)) {} else if (const int i = takes.indexOf (before); i >= 0) takes.set (i, after);
            clip->state.setProperty (ids::takePatterns, takes.joinIntoString (" "), &project.undo());
        }

        clip->state.setProperty (ids::patternRef, Project::numberOf (pattern), &project.undo());
        clip->setName (pattern[ids::name].toString());
        clip->setLoopRangeBeats ({ te::BeatPosition(), durationOf (ticksIn (pattern, ids::length)) });
    }

    project.edit().restartPlayback();
}

//==============================================================================
bool isPlacement (const te::MidiClip& clip)
{
    return clip.state.hasProperty (ids::patternRef);
}

static std::vector<SongNote> collectNotes (const te::AudioTrack& track, bool withFeel)
{
    std::vector<SongNote> notes;
    const auto bars = songtime::barsOf (track.edit);

    for (auto* clip : track.getClips())
    {
        const auto* midi = dynamic_cast<te::MidiClip*> (clip);
        if (midi == nullptr || ! isPlacement (*midi) || midi->isMuted()) continue;

        const auto pattern = track.edit.state.getChildWithName (ids::patterns).getChildWithProperty (ids::ref, midi->state[ids::patternRef]);
        const Ticks passLength = ticksIn (pattern, ids::length), start = notation::fromBeats (midi->getStartBeat().inBeats());
        const Ticks end = notation::fromBeats (midi->getEndBeat().inBeats()), firstPass = start - notation::fromBeats (midi->getOffsetInBeats().inBeats());
        if (passLength <= 0) continue;
        const auto feel = withFeel ? feelOf (track, pattern, bars.at (start).meter.bar()) : notation::Groove();

        for (const auto& tree : laneFor (pattern, track.itemID))
            if (const auto note = toNote (tree); ! note.mute && ! note.slide && note.start < passLength && plays (note, pattern, chanceClipOf (midi->state)))
            {
                const PlayedNote played (note, feel, passLength);
                const Ticks from = std::llround (played.start), to = std::llround (played.end);
                for (auto pass = firstPass; pass + from < end; pass += passLength)
                    if (pass + from >= start) notes.push_back ({ pass + from, std::min (pass + to, end), note.pitch, played.velocity });
            }
    }

    std::ranges::stable_sort (notes, {}, &SongNote::start);
    return notes;
}

std::vector<SongNote> notesOn (const te::AudioTrack& track)           { return collectNotes (track, true); }
std::vector<SongNote> writtenNotesOn (const te::AudioTrack& track)    { return collectNotes (track, false); }

std::vector<Ticks> hitsOn (const te::AudioTrack& track)
{
    std::vector<Ticks> hits;
    for (auto& note : notesOn (track)) hits.push_back (note.start);
    hits.erase (std::unique (hits.begin(), hits.end()), hits.end());
    return hits;
}

std::vector<Ticks> chokesOn (const te::AudioTrack& track)
{
    const auto* source = dynamic_cast<te::AudioTrack*> (te::findTrackForID (track.edit, te::EditItemID::fromVar (track.state[ids::chokedBy])));
    if (source == nullptr || source == &track) return {};

    // When both start together there is nothing older to cut off.
    const auto theirs = hitsOn (*source), ours = hitsOn (track);
    std::vector<Ticks> chokes;
    std::set_difference (theirs.begin(), theirs.end(), ours.begin(), ours.end(), std::back_inserter (chokes));
    return chokes;
}

/** Whether the track's first instrument understands NoteExpression.h. */
static bool hasBuiltInInstrument (const te::Track& track)
{
    for (auto* plugin : track.pluginList)
        if (plugin->isSynth())
            return plugin->getPluginType() == ids::devicePluginType;

    return false;
}

/** Whether its instrument is a plugin that gets a channel for each note. */
static bool listensToFingers (const te::Track& track)
{
    for (auto* plugin : track.pluginList)
        if (plugin->isSynth())
            return plugin->state[ids::sensesFingers];

    return false;
}

juce::MidiMessageSequence createPlaybackSequence (const te::MidiClip& clip)
{
    jassert (! clip.canUseProxy());
    juce::MidiMessageSequence sequence;
    const auto pattern = clip.edit.state.getChildWithName (ids::patterns).getChildWithProperty (ids::ref, clip.state[ids::patternRef]);
    const auto* track = clip.getClipTrack();

    if (! pattern.isValid() || track == nullptr)
        return sequence;

    const Ticks patternLength = ticksIn (pattern, ids::length);
    const int midiChannel = clip.getMidiChannel().getChannelNumber();
    const int clipNumber = chanceClipOf (clip.state);

    const auto lane = laneFor (pattern, track->itemID);
    const auto feel = feelOf (*track, pattern, songtime::barsOf (clip.edit).at (notation::fromBeats (clip.getStartBeat().inBeats())).meter.bar());
    const auto toBeats = [] (double ticks) { return ticks / (double) notation::ticksPerBeat; };
    const bool usesExpression = hasBuiltInInstrument (*track);
    std::vector<FingerChannels::Played> fingers;
    const bool usesFingers = ! usesExpression && listensToFingers (*track);
    const bool hasPanOrFine = std::any_of (lane.begin(), lane.end(), [] (auto tree) { return tree.hasProperty (ids::pan) || tree.hasProperty (ids::fine); });

    for (const auto& tree : lane)
    {
        const auto note = toNote (tree);

        if (note.mute || note.start >= patternLength || ! plays (note, pattern, clipNumber))
            continue;

        const PlayedNote played (note, feel, patternLength);

        if (usesFingers)
        {
            fingers.push_back ({ note, toBeats (played.start), toBeats (played.end), played.velocity });
            continue;
        }

        if (usesExpression && note.slide)
        {
            expression::addSlide (sequence, midiChannel, note, toBeats (played.start));
            continue;
        }

        // Sent for every note: starting mid-clip replays the last value of each controller.
        if (usesExpression && hasPanOrFine)
            expression::addPanAndFine (sequence, midiChannel, note, toBeats (played.start));

        sequence.addEvent (juce::MidiMessage::noteOn (midiChannel, note.pitch, (juce::uint8) played.velocity), toBeats (played.start));
        sequence.addEvent (juce::MidiMessage::noteOff (midiChannel, note.pitch, (juce::uint8) note.release), toBeats (played.end));
    }

    // A note that starts with a slide begins before it.
    std::stable_sort (fingers.begin(), fingers.end(), [] (auto& a, auto& b) { return std::pair (a.start, a.note.slide) < std::pair (b.start, b.note.slide); });
    FingerChannels::addTo (sequence, fingers);

    sequence.sort();
    sequence.updateMatchedPairs();
    return sequence;
}
}
