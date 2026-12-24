#include "TrackCommands.h"
#include "commands/ModulationCommands.h"
#include "commands/SendCommands.h"
#include "model/Patterns.h"
#include <vector>

namespace daw::commands
{
namespace
{
/** Gives each track that has notes in a pattern of the group a pattern and clips of its own. */
void shareOut (Transaction& t, juce::ValueTree pattern)
{
    auto& project = t.project;
    const auto placed = patterns::placements (project, Project::numberOf (pattern));

    for (auto& [channel, notes] : patterns::notesIn (project, pattern))
    {
        auto* track = project.track (channel);
        if (track == nullptr || notes.empty()) continue;

        // A copy keeps the swing and whatever else is said about the pattern. The other lanes go.
        auto own = patterns::duplicate (project, pattern);
        own.setProperty (ids::name, pattern[ids::name].toString() + ", " + track->getName(), &project.undo());
        own.setProperty (ids::owner, track->itemID.toVar(), &project.undo());
        for (int i = own.getNumChildren(); --i >= 0;)
            if (own.getChild (i)[ids::channel] != track->itemID.toVar()) own.removeChild (i, &project.undo());
        t.added ({ Kind::pattern, Project::numberOf (own) });

        for (auto& p : placed)
            if (const auto clip = patterns::place (project, own, p.start, p.length, p.offset))
            {
                if (p.mute) patterns::setMute (project, *patterns::findPlacement (project, clip->number), true);
                t.added (*clip);
            }
    }

    for (auto& p : placed) t.removed ({ Kind::clip, p.number });
    t.removed ({ Kind::pattern, Project::numberOf (pattern) });
    patterns::remove (project, pattern);
}
}

Result<Ok> TrackUngroup::run (Transaction& t, const Args& a)
{
    auto& project = t.project;

    for (auto ref : a.groups)
    {
        auto* group = project.track (ref.number);
        if (group == nullptr) return Error { "there is no " + Ref (ref).toString() };
        if (! Project::isGroup (*group)) return Error { Ref (ref).toString() + " is not a group" };

        for (auto& pattern : patterns::all (project))
            if (patterns::ownerOf (project, pattern) == group) shareOut (t, pattern);

        // They take the place of the group, in their order.
        const auto parent = group->getParentTrack() != nullptr ? group->getParentTrack()->itemID : te::EditItemID();
        auto above = group->itemID;
        std::vector<int> children;
        for (auto* track : project.tracks()) if (track->getParentTrack() == group) children.push_back (Project::numberOf (track->state));

        const auto color = group->getColour();

        for (int number : children)
        {
            // Without a color of its own a track has the one of its group.
            if (auto* track = project.track (number); track->getColour().isTransparent() && ! color.isTransparent())
            {
                track->setColour (color);
                t.changed ({ Kind::track, number }, "color");
            }

            project.edit().moveTrack (project.track (number), te::TrackInsertPoint (parent, above));
            above = project.track (number)->itemID;
            t.changed ({ Kind::track, number }, "group", Ref (ref).toString(), {});
        }

        group = project.track (ref.number);
        t.removed (ref);
        removeSendsTo (t, *group);
        removeRoutesFrom (t, *group);
        project.edit().deleteTrack (group);
    }

    return Ok {};
}
}
