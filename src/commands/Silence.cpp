#include "Silence.h"
#include "commands/DeviceCommands.h"
#include "model/Clips.h"

namespace daw::commands
{
namespace
{
struct Content { bool notes = false, audio = false; };

/** What the clips play on each track. The clips of a group play on all of its lanes. */
std::map<int, Content> contentOf (const Project& p)
{
    std::map<int, Content> found;
    std::set<int> placed;

    for (auto& clip : clips::all (p))
    {
        if (clip.audio == nullptr)                                              placed.insert (Project::numberOf (clip.notes.pattern));
        else if (const auto* track = clip.audio->getTrack(); track != nullptr)  found[Project::numberOf (track->state)].audio = true;
    }

    for (int pattern : placed)
        for (auto& [channel, notes] : patterns::notesIn (p, patterns::find (p, pattern)))
            if (! notes.empty()) found[channel].notes = true;

    return found;
}

int numberOfParent (const te::Track& t)
{
    const auto* parent = t.getParentTrack();
    return parent != nullptr ? Project::numberOf (parent->state) : 0;
}

bool isMuted (const te::Track& t)       { return t.state[te::IDs::mute]; }
bool isSoloed (const te::Track& t)      { return t.state[te::IDs::solo]; }
}

bool isDown (const te::VolumeAndPanPlugin& fader)
{
    return Project::levelOf (fader) <= inaudible && ! fader.volParam->hasAutomationPoints() && ! fader.volParam->hasActiveModifierAssignments();
}

std::set<int> silencedBySolo (const Project& p)
{
    const auto tracks = p.tracks();
    if (std::none_of (tracks.begin(), tracks.end(), [] (auto* t) { return isSoloed (*t); })) return {};

    std::set<int> heard, silenced;

    for (auto* t : tracks)
        if (isSoloed (*t) || (bool) t->state[te::IDs::soloIsolate] || heard.count (numberOfParent (*t)) > 0)
            heard.insert (Project::numberOf (t->state));

    for (auto t = tracks.rbegin(); t != tracks.rend(); ++t)
        if (const int parent = numberOfParent (**t); parent != 0 && heard.count (Project::numberOf ((*t)->state)) > 0)
            heard.insert (parent);

    for (auto* t : tracks)
        if (const int number = Project::numberOf (t->state); heard.count (number) == 0) silenced.insert (number);

    return silenced;
}

std::map<int, Silence> silentTracks (const Project& p)
{
    using Cause = Silence::Cause;
    const auto tracks = p.tracks();
    const auto silenced = silencedBySolo (p);
    const auto content = contentOf (p);
    std::map<int, Silence> found;

    const auto soloed = std::find_if (tracks.begin(), tracks.end(), [] (auto* t) { return isSoloed (*t); });

    for (auto* t : tracks)
    {
        const int number = Project::numberOf (t->state);
        const auto plays = content.find (number);
        if (Project::isGroup (*t) || plays == content.end()) continue;

        const Ref ref { Kind::track, number };
        const auto devices = p.devicesOn (ref);
        const bool needsInstrument = plays->second.notes && ! plays->second.audio;
        const bool hasInstrument = std::any_of (devices.begin(), devices.end(), [&] (auto* d) { return d->isSynth() && isActive (p, { Kind::device, Project::numberOf (d->state) }); });
        const bool isMissing = std::any_of (devices.begin(), devices.end(), [] (te::Plugin* d)
        {
            auto* external = dynamic_cast<te::ExternalPlugin*> (d);
            return external != nullptr && external->isSynth() && external->getAudioPluginInstance() == nullptr;
        });

        // The outermost of the groups that are muted, or the track itself.
        const te::Track* muted = nullptr;
        for (const te::Track* each = t; each != nullptr; each = each->getParentTrack()) if (isMuted (*each)) muted = each;

        const auto* volume = p.volumeOf (ref);

        if (needsInstrument && isMissing)                                   found[number] = { Cause::pluginMissing };
        else if (needsInstrument && ! hasInstrument)                        found[number] = { Cause::noInstrument };
        else if (muted != nullptr)                                          found[number] = { Cause::muted, muted != t ? Project::numberOf (muted->state) : 0 };
        else if (silenced.count (number) > 0)                               found[number] = { Cause::otherSoloed, Project::numberOf ((*soloed)->state) };
        else if (volume != nullptr && isDown (*volume))               found[number] = { Cause::levelDown };
    }

    return found;
}

std::string describe (const Project& p, const Silence& s)
{
    const auto name = [&] { return p.nameOf ({ Kind::track, s.by }); };

    switch (s.cause)
    {
        case Silence::Cause::noInstrument:  return "Choose a sound";
        case Silence::Cause::pluginMissing: return "Plugin missing";
        case Silence::Cause::muted:         return s.by == 0 ? "Muted" : name() + " is muted";
        case Silence::Cause::otherSoloed:   return name() + " is soloed";
        case Silence::Cause::levelDown:     return "Level is down";
        case Silence::Cause::none:          break;
    }

    return {};
}
}
