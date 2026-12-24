#include "Clips.h"
#include "ClipTakes.h"

namespace daw::clips
{
namespace
{
Clip fromNotes (patterns::Placement p)
{
    if (p.clips.empty()) return {};
    return { p.number, p.start, p.length, p.mute, std::move (p), nullptr };
}

Clip fromAudio (te::WaveAudioClip& clip)
{
    const auto start = notation::fromBeats (clip.getStartBeat().inBeats());
    return { Project::numberOf (clip.state), start, notation::fromBeats (clip.getEndBeat().inBeats()) - start, clip.isMuted(), {}, &clip };
}
}

std::vector<Clip> all (const Project& project)
{
    std::vector<Clip> clips;
    for (auto& p : patterns::placements (project)) clips.push_back (fromNotes (std::move (p)));
    for (auto* audio : audioclips::all (project))  clips.push_back (fromAudio (*audio));
    std::sort (clips.begin(), clips.end(), [] (auto& a, auto& b) { return std::pair (a.start, a.number) < std::pair (b.start, b.number); });
    return clips;
}

std::vector<Clip> find (const Project& project, const std::vector<int>& numbers)
{
    std::vector<Clip> clips;
    for (auto& p : patterns::findPlacements (project, numbers)) clips.push_back (fromNotes (std::move (p)));

    if (std::any_of (clips.begin(), clips.end(), [] (auto& c) { return c.number == 0; }))
        for (auto* audio : audioclips::all (project))
            for (std::size_t i = 0; i < numbers.size(); ++i)
                if (numbers[i] == Project::numberOf (audio->state)) clips[i] = fromAudio (*audio);

    return clips;
}

Clip find (const Project& project, int number)      { return std::move (find (project, std::vector { number }).front()); }

std::string nameOf (const Clip& clip)
{
    return (clip.audio != nullptr ? clip.audio->getName() : clip.notes.pattern[ids::name].toString()).toStdString();
}

void move (Project& project, const Clip& clip, Ticks start)
{
    if (clip.audio == nullptr) return patterns::setPosition (project, clip.notes, start, clip.length, clip.notes.offset);

    audioclips::put (*clip.audio, start, audioclips::placeOf (*clip.audio));
}

void trim (Project& project, const Clip& clip, Ticks start, Ticks end)
{
    if (clip.audio == nullptr)
    {
        // Going back past the first pass of the pattern reveals the end of the pass before it.
        const auto pass = (Ticks) (juce::int64) clip.notes.pattern[ids::length];
        return patterns::setPosition (project, clip.notes, start, end - start, ((clip.notes.offset + start - clip.start) % pass + pass) % pass);
    }

    audioclips::trim (project, *clip.audio, start, end);
    takes::windowTrimmed (project, *clip.audio, clip.start);
}

std::optional<Ref> copy (Project& project, const Clip& clip, Ticks start)
{
    if (clip.audio == nullptr)
    {
        const auto ref = patterns::place (project, clip.notes.pattern, start, clip.length, clip.notes.offset);
        if (ref && clip.mute) setMute (project, find (project, ref->number), true);
        return ref;
    }

    auto state = clip.audio->state.createCopy();
    te::EditItemID::remapIDs (state, nullptr, project.edit());
    auto* track = clip.audio->getClipTrack();
    auto* added = track != nullptr ? dynamic_cast<te::WaveAudioClip*> (track->insertClipWithState (state)) : nullptr;
    if (added == nullptr) return {};

    const auto ref = project.assignRef (added->state, Kind::clip);
    move (project, find (project, ref.number), start);
    return ref;
}

void moveToTrack (Project& project, te::WaveAudioClip& clip, te::AudioTrack& track)
{
    auto* undo = &project.undo();
    if (clip.state.hasProperty (ids::restsFrozen)) clip.state.setProperty (te::IDs::mute, false, undo);
    clip.state.removeProperty (ids::restsFrozen, undo);
    clip.state.removeProperty (ids::isFreeze, undo);
    clip.moveTo (track);
}

void setMute (Project& project, const Clip& clip, bool mute)
{
    if (clip.audio != nullptr) clip.audio->state.setProperty (te::IDs::mute, mute, &project.undo());
    else                       patterns::setMute (project, clip.notes, mute);
}

void remove (Project& project, const Clip& clip)
{
    if (clip.audio != nullptr) clip.audio->removeFromParent();
    else                       patterns::removePlacement (project, clip.notes);
}
}
