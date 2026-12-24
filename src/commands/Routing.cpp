#include "Routing.h"
#include "modulation/Modulator.h"
#include <set>

namespace daw::commands
{
namespace
{
/** Tracks whose sound goes straight into this one. */
std::vector<te::Track*> sourcesOf (const Project& project, const te::Track& track, const std::vector<te::Track*>& all)
{
    std::vector<te::Track*> sources;

    for (auto* plugin : track.pluginList)
        if (auto* source = te::findTrackForID (project.edit(), plugin->getSidechainSourceID()))
            sources.push_back (source);

    // A device moved by a follower hears what that listens to.
    for (auto* plugin : track.pluginList)
        for (auto& follower : modulation::followersOf (*plugin))
            if (auto* source = te::findTrackForID (project.edit(), follower->sourceTrack()); source != nullptr && source != &track)
                sources.push_back (source);

    for (auto* other : all)
    {
        const auto sends = project.sendsOn ({ Kind::track, Project::numberOf (other->state) });

        if (other->getParentTrack() == &track || std::any_of (sends.begin(), sends.end(), [&] (auto* s) { return Project::targetOf (*s) == Project::numberOf (track.state); }))
            sources.push_back (other);
    }

    return sources;
}
}

Ref channelOf (const Project& project, const te::Plugin& device)
{
    auto* track = device.getOwnerTrack();
    if (track == nullptr || track == project.edit().getMasterTrack()) return { Kind::master };
    return { Kind::track, Project::numberOf (track->state) };
}

Status checkForLoops (const Project& project)
{
    const auto all = project.tracks();
    std::set<const te::Track*> finished;
    std::vector<const te::Track*> path;

    const std::function<Status (const te::Track&)> visit = [&] (const te::Track& track) -> Status
    {
        if (&track == project.edit().getMasterTrack()) return Error { "this would make a feedback loop: a track can't follow the master, which hears every track" };
        if (finished.contains (&track)) return Ok {};

        if (const auto start = std::find (path.begin(), path.end(), &track); start != path.end())
        {
            std::string names = Ref { Kind::track, Project::numberOf (track.state) }.toString();
            for (auto i = path.end(); i != start;) names += " > " + Ref { Kind::track, Project::numberOf ((*--i)->state) }.toString();
            return Error { "this would make a feedback loop: " + names };
        }

        path.push_back (&track);
        for (auto* source : sourcesOf (project, track, all))
            if (auto status = visit (*source); ! status) return status;

        path.pop_back();
        finished.insert (&track);
        return Ok {};
    };

    for (auto* track : all)
        if (auto status = visit (*track); ! status) return status;

    return Ok {};
}

Status insertDevice (Transaction& t, te::Plugin& device, Ref channel, int index)
{
    auto* list = t.project.deviceListOf (channel);
    if (list == nullptr) return Error { "there is no " + channel.toString() };

    if (device.isSynth() && (channel.kind == Kind::master || Project::isGroup (*t.project.track (channel.number))))
        return Error { "an instrument needs a track; " + channel.toString() + " only takes effects" };

    // Nothing goes ahead of the sound that other tracks send here.
    for (auto* plugin : *list)
        if (dynamic_cast<te::AuxReturnPlugin*> (plugin) != nullptr) index = std::max (index, list->indexOf (plugin) + 1);

    list->insertPlugin (te::Plugin::Ptr (&device), index, nullptr);
    if (list->indexOf (&device) < 0) return Error { channel.toString() + " can't take more devices" };
    return checkForLoops (t.project);
}
}
