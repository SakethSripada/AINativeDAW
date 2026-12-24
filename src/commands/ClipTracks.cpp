#include "ClipTracks.h"
#include "commands/TrackSound.h"
#include "model/ClipTakes.h"

namespace daw::commands
{
namespace
{
std::string nameOfClip (const clips::Clip& c)       { return Ref { Kind::clip, c.number }.toString(); }

/** Why a clip can't play on a track. */
Status check (const Project& p, const clips::Clip& clip, const te::Track& target)
{
    const auto track = Ref { Kind::track, Project::numberOf (target.state) }.toString();
    if (clip.audio != nullptr) return Ok {};

    for (int number : takes::patternsOf (p, clip))
        if (const auto* owner = patterns::ownerOf (p, patterns::find (p, number)); clip.notes.clips.size() > 1 || owner == nullptr || Project::isGroup (*owner))
            return Error { nameOfClip (clip) + " holds the notes of a whole group; a single track can't play it" };

    switch (kindOf (p, target))
    {
        case TrackKind::audio:      return Error { track + " holds audio and has no instrument for the notes of " + nameOfClip (clip) };
        case TrackKind::returns:    return Error { track + " only plays what is sent to it, not the notes of " + nameOfClip (clip) };
        default:                    return Ok {};
    }
}

/** Every pattern that the clips play or have among their takes, and the one that each will use on the track. */
std::map<int, int> takePatternsAlong (Transaction& t, const std::vector<clips::Clip>& moving, te::AudioTrack& target)
{
    auto& p = t.project;
    std::map<int, std::vector<std::string>> staying;            // the clips of each pattern that don't move
    for (auto& c : clips::all (p))
        if (c.audio == nullptr && std::ranges::count (moving, c.number, &clips::Clip::number) == 0)
            for (int number : takes::patternsOf (p, c)) staying[number].push_back (nameOfClip (c));

    std::map<int, int> now;
    for (auto& c : moving)
        for (int number : takes::patternsOf (p, c))
        {
            if (now.contains (number)) continue;
            auto pattern = patterns::find (p, number);
            const auto others = staying.find (number);

            if (others != staying.end())
            {
                pattern = patterns::duplicate (p, pattern);
                const Ref copy { Kind::pattern, Project::numberOf (pattern) };
                t.added (copy);
                t.notice (nameOfClip (c) + " was unlinked: it now plays " + copy.toString() + ", its own copy of " + Ref { Kind::pattern, number }.toString() + ", which "
                            + others->second.front() + (others->second.size() > 1 ? " and others go" : " goes") + " on playing");
            }

            patterns::setOwner (p, pattern, target);
            now[number] = Project::numberOf (pattern);
        }

    return now;
}
}

Status moveToTrack (Transaction& t, const std::vector<clips::Clip>& found, TrackRef to)
{
    auto& p = t.project;
    auto* target = dynamic_cast<te::AudioTrack*> (p.track (to.number));
    if (target == nullptr) return Error { Ref (to).toString() + (p.track (to.number) != nullptr ? " is a group; clips go on one of its tracks" : " doesn't exist") };

    std::vector<clips::Clip> notes;

    for (auto& c : found)
    {
        const auto* before = c.audio != nullptr ? c.audio->getTrack() : c.notes.clips.front()->getTrack();
        if (before == target) continue;
        if (auto status = check (p, c, *target); ! status) return status;
        t.changed ({ Kind::clip, c.number }, "track", Ref { Kind::track, Project::numberOf (before->state) }.toString(), Ref (to).toString());
        if (c.audio != nullptr) clips::moveToTrack (p, *c.audio, *target);
        else                    notes.push_back (c);
    }

    const auto now = takePatternsAlong (t, notes, *target);

    for (auto& c : notes)
    {
        auto takes = takes::patternsOf (p, c);
        for (int& number : takes) number = now.at (number);
        if (const int before = Project::numberOf (c.notes.pattern); now.at (before) != before) patterns::setPattern (p, c.notes, patterns::find (p, now.at (before)));
        takes::setPatterns (p, c, takes);
        clips::moveToTrack (p, *c.notes.clips.front(), *target);
    }

    return Ok {};
}
}
