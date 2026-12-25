#include "TrackCommands.h"
#include "commands/ChannelUtility.h"
#include "commands/Properties.h"
#include "commands/ModulationCommands.h"
#include "commands/PatternCommands.h"
#include "commands/Routing.h"
#include "commands/SendCommands.h"
#include "commands/SoloCommands.h"
#include "model/Patterns.h"
#include "model/PluginOutput.h"
#include "notation/Pitch.h"

namespace daw::commands
{
namespace
{
Result<te::Track*> trackFor (const Transaction& t, TrackRef ref)
{
    if (auto* track = t.project.track (ref.number)) return track;
    return Error { "there is no " + Ref (ref).toString() };
}

Result<te::Track*> groupFor (const Transaction& t, TrackRef ref)
{
    auto track = trackFor (t, ref);
    if (track && ! Project::isGroup (**track)) return Error { Ref (ref).toString() + " is not a group" };
    return track;
}

te::Track* lastTrackIn (const Project& project, const te::Track* group)
{
    te::Track* last = nullptr;

    for (auto* track : project.tracks())
        if (track->getParentTrack() == group)
            last = track;

    return last;
}

te::EditItemID idOf (const te::Track* track)    { return track != nullptr ? track->itemID : te::EditItemID(); }

/** Where a new track goes. The tempo, marker and similar tracks stay above everything else. */
te::TrackInsertPoint endOf (const Project& project, const te::Track* group)
{
    if (auto* last = lastTrackIn (project, group))
        return { idOf (group), idOf (last) };

    return group != nullptr ? te::TrackInsertPoint (idOf (group), {}) : te::TrackInsertPoint::getEndOfTracks (project.edit());
}

te::TrackInsertPoint topOf (const Project& project)
{
    te::Track* above = nullptr;

    for (auto* track : te::getTopLevelTracks (project.edit()))
        if (! track->isAudioTrack() && ! track->isFolderTrack() && ! track->isMasterTrack())
            above = track;

    return { te::EditItemID(), idOf (above) };
}

Error limitReached()    { return { "the project has as many tracks as it can hold" }; }

/** A pattern of an outer group loses its lane for each deleted track, and goes when none are left. */
void removeLanes (Transaction& t, const te::Track& deleted)
{
    for (auto& pattern : patterns::all (t.project))
    {
        auto* owner = patterns::ownerOf (t.project, pattern);
        const bool ownerGoes = owner == nullptr || owner == &deleted || owner->isAChildOf (deleted);

        if (! ownerGoes)
            for (int i = pattern.getNumChildren(); --i >= 0;)
            {
                auto* track = te::findTrackForID (t.project.edit(), te::EditItemID::fromVar (pattern.getChild (i)[ids::channel]));
                if (track == nullptr || track == &deleted || track->isAChildOf (deleted))
                    pattern.removeChild (i, &t.project.undo());
            }

        if (ownerGoes || pattern.getNumChildren() == 0)
        {
            t.removed ({ Kind::pattern, Project::numberOf (pattern) });
            patterns::remove (t.project, pattern);
        }
    }
}

/** Gives the copies their own numbers, patterns and clips. */
void separateCopy (Transaction& t, te::Track& source, te::Track& copy)
{
    std::map<juce::String, te::Track*> copies;
    std::map<int, int> numbers, devices;    // of the tracks and their devices, from old to new
    std::vector<te::Track*> sources { &source }, targets { &copy };

    for (auto* child : source.getAllSubTracks (true)) sources.push_back (child);
    for (auto* child : copy.getAllSubTracks (true))   targets.push_back (child);
    jassert (sources.size() == targets.size());

    for (std::size_t i = 0; i < std::min (sources.size(), targets.size()); ++i)
    {
        auto& target = *targets[i];
        copies[sources[i]->itemID.toString()] = &target;

        const auto ref = t.project.assignRef (target.state, Kind::track);
        for (auto* device : t.project.devicesOn (ref))
        {
            const int old = Project::numberOf (device->state);
            devices[old] = t.project.assignRef (device->state, Kind::device).number;
        }

        for (auto* send : t.project.sendsOn (ref))     t.project.assignRef (send->state, Kind::device);
        for (auto* m : t.project.modulatorsOn (ref))   t.project.assignRef (m->state, Kind::modulator);
        numbers[Project::numberOf (sources[i]->state)] = ref.number;

        if (auto* clipTrack = dynamic_cast<te::ClipTrack*> (&target))
            for (auto* clip : juce::Array<te::Clip*> (clipTrack->getClips()))
            {
                if (auto* midi = dynamic_cast<te::MidiClip*> (clip); midi != nullptr && patterns::isPlacement (*midi))
                    midi->removeFromParent();
                else if (dynamic_cast<te::WaveAudioClip*> (clip) != nullptr)
                    t.project.assignRef (clip->state, Kind::clip);
            }
    }

    // A copied kit's hats choke each other rather than the original's.
    for (auto* target : targets)
        if (const auto source = copies.find (target->state[ids::chokedBy].toString()); source != copies.end())
            target->state.setProperty (ids::chokedBy, source->second->itemID.toVar(), nullptr);

    // A track that plays an output of a plugin follows the plugin that was copied with it.
    for (auto* target : targets)
        if (auto* output = outputs::playedBy (*target))
            if (const auto number = devices.find (output->device()); number != devices.end())
                output->state.setProperty (ids::outputOf, number->second, nullptr);

    // Sends between tracks that were copied together stay between the copies. Others still go to
    // the original, and nothing is sent to a copy that wasn't sent to it before.
    for (auto* track : targets)
        for (auto* plugin : track->pluginList)
        {
            const bool isReturn = dynamic_cast<te::AuxReturnPlugin*> (plugin) != nullptr;
            if (! isReturn && dynamic_cast<te::AuxSendPlugin*> (plugin) == nullptr) continue;
            if (const auto number = numbers.find (plugin->state[te::IDs::busNum]); number != numbers.end())
                plugin->state.setProperty (te::IDs::busNum, number->second, &t.project.undo());
        }

    for (auto& pattern : patterns::all (t.project))
    {
        const auto owner = copies.find (pattern[ids::owner].toString());

        if (owner == copies.end())
        {
            // The clips of a group around it play on the copy as well.
            const auto notes = patterns::notesIn (t.project, pattern);
            for (std::size_t i = 0; i < std::min (sources.size(), targets.size()); ++i)
                if (const auto lane = notes.find (Project::numberOf (sources[i]->state)); lane != notes.end() && ! lane->second.empty())
                {
                    patterns::setNotes (t.project, pattern, Project::numberOf (targets[i]->state), lane->second);
                    t.changed ({ Kind::pattern, Project::numberOf (pattern) }, "notes");
                }
            continue;
        }

        const auto clips = patterns::placements (t.project, Project::numberOf (pattern));
        auto duplicate = patterns::duplicate (t.project, pattern);
        duplicate.setProperty (ids::owner, owner->second->itemID.toVar(), nullptr);

        for (auto lane : duplicate)
            if (const auto channel = copies.find (lane[ids::channel].toString()); channel != copies.end())
                lane.setProperty (ids::channel, channel->second->itemID.toVar(), nullptr);

        for (auto& clip : clips)
            if (const auto placed = patterns::place (t.project, duplicate, clip.start, clip.length, clip.offset))
                if (clip.mute)
                    patterns::setMute (t.project, *patterns::findPlacement (t.project, placed->number), true);
    }
}
}

//==============================================================================
Result<TrackRef> TrackAdd::run (Transaction& t, const Args& a)
{
    te::Track* group = nullptr;

    if (a.in)
    {
        const auto found = groupFor (t, *a.in);
        if (! found) return found.error();
        group = *found;
    }

    auto place = endOf (t.project, group);

    if (a.after)
    {
        const auto previous = trackFor (t, *a.after);
        if (! previous) return previous.error();
        place = { idOf ((*previous)->getParentTrack()), idOf (*previous) };
    }

    const auto track = t.project.edit().insertNewAudioTrack (place, nullptr);
    if (track == nullptr) return limitReached();

    track->setName (juce::String (juce::CharPointer_UTF8 (a.name.c_str())));
    const auto ref = t.project.assignRef (track->state, Kind::track);
    t.added (ref);
    return TrackRef { ref.number };
}

Result<TrackRef> TrackGroup::run (Transaction& t, const Args& a)
{
    std::vector<te::Track*> children;

    for (auto ref : a.tracks.value_or (std::vector<TrackRef>()))
    {
        const auto track = trackFor (t, ref);
        if (! track) return track.error();
        children.push_back (*track);
    }

    // The group takes the place of its first track.
    auto place = endOf (t.project, nullptr);
    if (! children.empty()) place = te::TrackInsertPoint (*children.front(), true);

    const auto group = t.project.edit().insertNewFolderTrack (place, nullptr, true);
    if (group == nullptr) return limitReached();

    group->setName (juce::String (juce::CharPointer_UTF8 (a.name.c_str())));
    const auto ref = t.project.assignRef (group->state, Kind::track);
    t.added (ref);

    for (auto* child : children)
    {
        t.project.edit().moveTrack (child, endOf (t.project, group.get()));
        t.changed ({ Kind::track, Project::numberOf (child->state) }, "group", {}, ref.toString());
    }

    if (auto status = checkForLoops (t.project); ! status) return status.error();

    return TrackRef { ref.number };
}

Result<Ok> TrackMove::run (Transaction& t, const Args& a)
{
    if (a.after && a.in) return Error { "takes either after or in, not both" };

    te::Track* previous = nullptr;
    te::Track* group = nullptr;

    if (a.after)
    {
        const auto found = trackFor (t, *a.after);
        if (! found) return found.error();
        previous = *found;
        group = previous->getParentTrack();
    }

    if (a.in)
    {
        const auto found = groupFor (t, *a.in);
        if (! found) return found.error();
        group = *found;
        previous = a.top.value_or (false) ? nullptr : lastTrackIn (t.project, group);
    }

    for (auto ref : a.tracks)
    {
        const auto found = trackFor (t, ref);
        if (! found) return found.error();
        auto* track = *found;
        if (track == previous) continue;
        if (group == track || (group != nullptr && group->isAChildOf (*track))) return Error { "a group can't go inside itself" };

        const auto place = previous != nullptr || group != nullptr ? te::TrackInsertPoint (idOf (group), idOf (previous)) : topOf (t.project);
        t.project.edit().moveTrack (track, place);
        t.changed (ref, "place");
        previous = t.project.track (ref.number);
    }

    return checkForLoops (t.project);
}

Result<TrackRef> TrackCopy::run (Transaction& t, const Args& a)
{
    const auto source = trackFor (t, a.track);
    if (! source) return source.error();

    const auto copy = t.project.edit().copyTrack (*source, te::TrackInsertPoint (**source, false));
    if (copy == nullptr) return limitReached();

    separateCopy (t, **source, *copy);
    copy->setName (a.name ? juce::String (juce::CharPointer_UTF8 (a.name->c_str())) : (*source)->getName() + " copy");
    if (a.name) copy->state.removeProperty (ids::namedBySound, &t.project.undo());
    const TrackRef ref { Project::numberOf (copy->state) };
    t.added (ref);
    return ref;
}

namespace
{
/** This track, or one of a group's. */
bool isRecording (te::Track& track)
{
    auto* context = track.edit.getTransport().getCurrentPlaybackContext();
    if (context == nullptr) return false;
    auto tracks = track.getAllSubTracks (true);
    tracks.add (&track);

    for (auto* input : context->getAllInputs())
        for (auto* t : tracks)
            if (input->isRecording (t->itemID)) return true;

    return false;
}
}

Result<Ok> TrackDelete::run (Transaction& t, const Args& a)
{
    for (auto ref : a.tracks)
    {
        const auto track = trackFor (t, ref);
        if (! track) return track.error();
        if (isRecording (**track)) return Error { Ref (ref).toString() + " is being recorded; stop that first" };
        t.removed (ref);
        removeLanes (t, **track);
        removeSendsTo (t, **track);
        removeRoutesFrom (t, **track);
        t.project.edit().deleteTrack (*track);
    }

    return Ok {};
}

//==============================================================================
namespace
{
/** Tracks and the master share these. */
void addChannelProperties (Registry& r, Kind kind)
{
    r.add (automatable (numberProperty (kind, "vol", "Fader level", { -100, 6, Unit::decibels },
        [] (const Project& p, Ref ref) { auto* v = p.volumeOf (ref); return v != nullptr ? Project::levelOf (*v) : 0.0; },
        [] (Transaction& t, Ref ref, double value)
        {
            if (auto* v = t.project.volumeOf (ref))
                setParameter (t, *v->volParam, te::decibelsToVolumeFaderPosition ((float) value));
        }),
        [] (const Project& p, Ref ref) { auto* v = p.volumeOf (ref); return v != nullptr ? v->volParam.get() : nullptr; }, faderDecibels, faderPosition));

    r.add (automatable (numberProperty (kind, "pan", "Left (-100) to right (100)", { -100, 100 },
        [] (const Project& p, Ref ref) { auto* v = p.volumeOf (ref); return v != nullptr ? Project::panOf (*v) * 100.0 : 0.0; },
        [] (Transaction& t, Ref ref, double value)
        {
            if (auto* v = t.project.volumeOf (ref))
                setParameter (t, *v->panParam, (float) (value / 100.0));
        }),
        [] (const Project& p, Ref ref) { auto* v = p.volumeOf (ref); return v != nullptr ? v->panParam.get() : nullptr; },
        [] (double pan) { return pan * 100.0; }, [] (double percent) { return percent / 100.0; }));

    r.add (numberProperty (kind, "width", "Stereo width, set by a Utility behind the other devices: 0% is mono, 100% as it is", { 0, 200, Unit::percent },
        [] (const Project& p, Ref ref) { return utilityValue (p, ref, UtilitySetting::width); },
        [] (Transaction& t, Ref ref, double value) { (void) setUtilityValue (t, ref, UtilitySetting::width, value); }));      // a Utility goes on any channel, so it can't fail
}

PropertyInfo stateToggle (std::string name, std::string doc, juce::Identifier property)
{
    return toggleProperty (Kind::track, std::move (name), std::move (doc),
        [property] (const Project& p, Ref ref) { auto* track = p.track (ref.number); return track != nullptr && (bool) track->state[property]; },
        [property] (Transaction& t, Ref ref, bool value) { t.project.track (ref.number)->state.setProperty (property, value, &t.project.undo()); });
}
}

void addTrackCommands (Registry& r)
{
    r.add<TrackAdd>();
    r.add<TrackGroup>();
    r.add<TrackUngroup>();
    r.add<TrackMove>();
    r.add<TrackCopy>();
    r.add<TrackDelete>();

    addChannelProperties (r, Kind::track);
    addChannelProperties (r, Kind::master);
    r.add (numberProperty (Kind::track, "delay", "Plays the track later, or earlier below 0, set by a Utility behind the other devices. Lines up tracks that cancel each other", { -100, 100, Unit::milliseconds },
        [] (const Project& p, Ref ref) { return utilityValue (p, ref, UtilitySetting::delay); },
        [] (Transaction& t, Ref ref, double value) { (void) setUtilityValue (t, ref, UtilitySetting::delay, value); }));
    r.add (stateToggle ("mute", "Silence the track", te::IDs::mute));
    auto solo = stateToggle ("solo", "Hear only soloed tracks", te::IDs::solo);
    solo.set = [set = solo.set] (Transaction& t, Ref ref, const std::string& value)
    {
        forgetIsolation (t);            // what is soloed now was chosen
        return set (t, ref, value);
    };
    r.add (std::move (solo));

    r.add (textProperty (Kind::track, "name", "Name of the track",
        [] (const Project& p, Ref ref) { return p.nameOf (ref); },
        [] (Transaction& t, Ref ref, const std::string& name) -> Status
        {
            auto* track = t.project.track (ref.number);
            const auto before = t.project.nameOf (ref);
            track->setName (juce::String (juce::CharPointer_UTF8 (name.c_str())));
            renamePatternsWith (t, *track, before, name);
            track->state.removeProperty (ids::namedBySound, &t.project.undo());         // it was chosen, so it stays
            return Ok {};
        }));

    r.add (textProperty (Kind::track, "color", "Color as #rrggbb",
        [] (const Project& p, Ref ref) { return "#" + p.track (ref.number)->getColour().toDisplayString (false).toLowerCase().toStdString(); },
        [] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            const auto digits = juce::String (text).trimCharactersAtStart ("#");
            if (digits.length() != 6 || ! digits.containsOnly ("0123456789abcdefABCDEF")) return Error { "'" + text + "' is not a color; write #e06c4f" };
            t.project.track (ref.number)->setColour (juce::Colour (0xff000000u | (juce::uint32) digits.getHexValue32()));
            return Ok {};
        }));

    auto choke = textProperty (Kind::track, "choke", "Track whose notes cut this one's sound short, as a closed hat does an open one, or none. Built-in instruments only",
        [] (const Project& p, Ref ref) -> std::string
        {
            auto* source = te::findTrackForID (p.edit(), te::EditItemID::fromVar (p.track (ref.number)->state[ids::chokedBy]));
            return source != nullptr ? Ref { Kind::track, Project::numberOf (source->state) }.toString() : "none";
        },
        [] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            auto& state = t.project.track (ref.number)->state;

            if (text == "none")
            {
                state.removeProperty (ids::chokedBy, &t.project.undo());
                return Ok {};
            }

            const auto source = t.project.find (text, { Kind::track });
            if (! source) return source.error();
            auto* track = source->kind == Kind::track ? t.project.track (source->number) : nullptr;
            if (track == nullptr || Project::isGroup (*track)) return Error { "'" + text + "' is not a track with notes of its own" };
            if (*source == ref) return Error { "a track can't choke itself; its notes already cut each other off if its instrument plays one at a time" };
            state.setProperty (ids::chokedBy, track->itemID.toVar(), &t.project.undo());
            return Ok {};
        });
    choke.type = PropertyInfo::Type::object;
    r.add (std::move (choke));

    r.add (textProperty (Kind::track, "root", "Pitch played by notes written without one, e.g. C4",
        [] (const Project& p, Ref ref) { return notation::printPitch (Project::rootPitch (*p.track (ref.number))); },
        [] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            const auto pitch = notation::parsePitch (text);
            if (! pitch) return pitch.error();
            t.project.track (ref.number)->state.setProperty (ids::rootPitch, *pitch, &t.project.undo());
            return Ok {};
        }));
}
}
