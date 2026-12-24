#include "DrumCommands.h"
#include "commands/SoundUse.h"
#include "commands/TrackCommands.h"
#include "commands/TrackSound.h"
#include "model/Patterns.h"

namespace daw::commands
{
namespace
{
/** A group in the place of a track that plays drums, with that track in it. Nothing sounds different. */
Result<TrackRef> groupAround (Transaction& t, TrackRef drums)
{
    auto& track = *t.project.track (drums.number);
    const auto name = t.project.nameOf (Ref (drums));

    // Before the track moves, because patterns are found by the track that they belong to.
    std::vector<juce::ValueTree> own;
    for (auto& pattern : patterns::all (t.project)) if (patterns::ownerOf (t.project, pattern) == &track) own.push_back (pattern);

    const auto group = TrackGroup::run (t, { name, std::vector { drums } });
    if (! group) return group;
    auto& folder = *t.project.track (group->number);
    folder.setColour (track.getColour());
    for (auto& pattern : own)
    {
        patterns::giveToGroup (t.project, pattern, folder);
        t.changed ({ Kind::pattern, Project::numberOf (pattern) }, "track", Ref (drums).toString(), Ref (*group).toString());
    }

    // Two of one name side by side would say nothing about which is which.
    if (const auto sound = soundOf (t.project, track); sound && ! sound->name.empty() && sound->name != name)
    {
        track.setName (juce::String::fromUTF8 (sound->name.c_str()));
        t.changed (Ref (drums), "name", name, sound->name);
    }

    return group;
}
}

Result<TrackRef> DrumAdd::run (Transaction& t, const Args& a)
{
    const Ref ref (a.to);
    auto* track = t.project.track (a.to.number);
    if (track == nullptr) return Error { "there is no " + ref.toString() };
    if (kindOf (t.project, *track) != TrackKind::drums && ! Project::isGroup (*track)) return Error { ref.toString() + " doesn't play drums; add a track of its own with sound.add" };

    // A drum of a group stands for the whole group.
    auto group = a.to;
    if (! Project::isGroup (*track))
    {
        if (auto* parent = track->getParentTrack(); parent != nullptr && kindOf (t.project, *parent) == TrackKind::drums) group = { Project::numberOf (parent->state) };
        else if (const auto made = groupAround (t, a.to)) group = *made;
        else return made.error();
    }

    if (a.sound) return SoundAdd::run (t, { *a.sound, {}, group, a.name });
    return TrackAdd::run (t, { a.name.value_or ("Drum"), group, {} });
}

void addDrumCommands (Registry& r)      { r.add<DrumAdd>(); }
}
