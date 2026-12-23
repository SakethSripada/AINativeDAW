#include "Patterns.h"

namespace daw::patterns
{
namespace
{
juce::ValueTree laneFor (const juce::ValueTree& pattern, te::EditItemID channel)
{
    return pattern.getChildWithProperty (ids::channel, channel.toVar());
}

te::EditItemID idOf (const juce::ValueTree& tree)
{
    return te::EditItemID::fromID (tree);
}

void setClipLoop (te::MidiClip& clip, double patternLength)
{
    clip.setLoopRangeBeats ({ te::BeatPosition(), te::BeatDuration::fromBeats (patternLength) });
}

te::MidiClip* addPlacementClip (te::AudioTrack& track, const juce::ValueTree& pattern,
                                te::EditItemID placement, te::BeatRange range)
{
    auto& edit = track.edit;
    auto clip = track.insertMIDIClip (pattern[ids::name].toString(), edit.tempoSequence.toTime (range), nullptr);

    if (clip == nullptr)
        return nullptr;

    auto* undo = &edit.getUndoManager();
    clip->state.setProperty (ids::patternId, idOf (pattern).toVar(), undo);
    clip->state.setProperty (ids::placementId, placement.toVar(), undo);
    clip->setUsesProxy (false);     // a proxied clip would ask for its events in seconds and unlooped
    setClipLoop (*clip, pattern[ids::length]);
    return clip.get();
}

/** A channel that joins a pattern after it was placed needs a clip in every existing placement. */
void addMissingPlacementClips (te::Edit& edit, const juce::ValueTree& pattern, te::EditItemID channel)
{
    auto* track = dynamic_cast<te::AudioTrack*> (te::findTrackForID (edit, channel));
    std::map<juce::int64, te::MidiClip*> placements;

    for (auto* clip : clipsUsing (edit, idOf (pattern)))
        placements.emplace ((juce::int64) clip->state[ids::placementId], clip);

    if (track == nullptr)
        return;

    for (auto& [placement, existing] : placements)
        if (auto* added = addPlacementClip (*track, pattern, te::EditItemID::fromVar (placement),
                                            { existing->getStartBeat(), existing->getEndBeat() }))
            added->setOffset (existing->getPosition().getOffset());
}
}

juce::ValueTree create (te::Edit& edit, const juce::String& name, double lengthInBeats)
{
    auto* undo = &edit.getUndoManager();
    juce::ValueTree pattern (ids::pattern);
    edit.createNewItemID().writeID (pattern, nullptr);
    pattern.setProperty (ids::name, name, nullptr);
    pattern.setProperty (ids::length, lengthInBeats, nullptr);

    edit.state.getOrCreateChildWithName (ids::patterns, undo).appendChild (pattern, undo);
    return pattern;
}

juce::ValueTree find (const te::Edit& edit, te::EditItemID patternId)
{
    return edit.state.getChildWithName (ids::patterns).getChildWithProperty (ids::id, patternId.toVar());
}

juce::ValueTree addNote (te::Edit& edit, juce::ValueTree pattern, te::EditItemID channel, const Note& note)
{
    auto* undo = &edit.getUndoManager();
    auto lane = laneFor (pattern, channel);

    if (! lane.isValid())
    {
        lane = juce::ValueTree (ids::lane);
        lane.setProperty (ids::channel, channel.toVar(), nullptr);
        pattern.appendChild (lane, undo);
        addMissingPlacementClips (edit, pattern, channel);
    }

    juce::ValueTree tree (ids::note);
    tree.setProperty (ids::pitch, juce::jlimit (0, 127, note.pitch), nullptr);
    tree.setProperty (ids::start, note.start, nullptr);
    tree.setProperty (ids::length, note.length, nullptr);
    tree.setProperty (ids::velocity, juce::jlimit (1, 127, note.velocity), nullptr);
    lane.appendChild (tree, undo);
    edit.restartPlayback();
    return tree;
}

void removeNote (te::Edit& edit, juce::ValueTree note)
{
    note.getParent().removeChild (note, &edit.getUndoManager());
    edit.restartPlayback();
}

void setLength (te::Edit& edit, juce::ValueTree pattern, double lengthInBeats)
{
    pattern.setProperty (ids::length, lengthInBeats, &edit.getUndoManager());

    for (auto* clip : clipsUsing (edit, idOf (pattern)))
        setClipLoop (*clip, lengthInBeats);
}

te::EditItemID place (te::Edit& edit, juce::ValueTree pattern, double startBeat, double lengthInBeats)
{
    const auto placement = edit.createNewItemID();
    const te::BeatRange range { te::BeatPosition::fromBeats (startBeat), te::BeatDuration::fromBeats (lengthInBeats) };

    for (const auto& lane : pattern)
        if (auto* track = dynamic_cast<te::AudioTrack*> (te::findTrackForID (edit, te::EditItemID::fromVar (lane[ids::channel]))))
            addPlacementClip (*track, pattern, placement, range);

    return placement;
}

juce::Array<te::MidiClip*> clipsUsing (te::Edit& edit, te::EditItemID patternId)
{
    juce::Array<te::MidiClip*> result;

    for (auto* track : te::getAudioTracks (edit))
        for (auto* clip : track->getClips())
            if (auto* midi = dynamic_cast<te::MidiClip*> (clip))
                if (isPlacement (*midi) && te::EditItemID::fromVar (midi->state[ids::patternId]) == patternId)
                    result.add (midi);

    return result;
}

bool isPlacement (const te::MidiClip& clip)
{
    return clip.state.hasProperty (ids::patternId);
}

juce::MidiMessageSequence createPlaybackSequence (const te::MidiClip& clip)
{
    jassert (! clip.canUseProxy());
    juce::MidiMessageSequence sequence;
    const auto pattern = find (clip.edit, te::EditItemID::fromVar (clip.state[ids::patternId]));
    const auto* track = clip.getClipTrack();

    if (! pattern.isValid() || track == nullptr)
        return sequence;

    const double patternLength = pattern[ids::length];
    const int channel = clip.getMidiChannel().getChannelNumber();

    for (const auto& note : laneFor (pattern, track->itemID))
    {
        const double start = note[ids::start];

        if (note[ids::mute] || start < 0 || start >= patternLength)
            continue;

        const int pitch = note[ids::pitch];
        sequence.addEvent (juce::MidiMessage::noteOn (channel, pitch, (juce::uint8) (int) note[ids::velocity]), start);
        sequence.addEvent (juce::MidiMessage::noteOff (channel, pitch), juce::jmin (patternLength, start + (double) note[ids::length]));
    }

    sequence.sort();
    sequence.updateMatchedPairs();
    return sequence;
}
}
