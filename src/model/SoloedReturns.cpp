#include "SoloedReturns.h"
#include "modulation/Modulator.h"
#include <algorithm>

namespace daw::solo
{
namespace
{
te::AuxReturnPlugin* returnOn (te::Track& track)
{
    for (auto* plugin : track.pluginList) if (auto* found = dynamic_cast<te::AuxReturnPlugin*> (plugin)) return found;
    return nullptr;
}
}

bool feedsSoloedReturn (te::AuxSendPlugin& send)
{
    const auto* from = send.getOwnerTrack();
    if (from == nullptr || ! send.isEnabled() || from->isMuted (true) || ! send.edit.areAnyTracksSolo()) return false;
    for (auto* track : te::getAllTracks (send.edit))
        if (track->isSolo (true))
            if (const auto* bus = returnOn (*track); bus != nullptr && bus->busNumber == send.getBusNumber()) return true;
    return false;
}

bool feedsSoloedReturn (te::Track& track)
{
    for (auto* send : track.pluginList.getPluginsOfType<te::AuxSendPlugin>()) if (feedsSoloedReturn (*send)) return true;
    return false;
}

bool changesWhatWorks (te::Edit& edit, const juce::ValueTree& state, const juce::Identifier& property)
{
    const bool isSolo = property == te::IDs::solo;
    if (! isSolo && property != te::IDs::mute) return false;

    // What a group is set to goes for the tracks in it.
    const auto isMeant = [&] (te::Track& track) { return track.state == state || track.state.isAChildOf (state); };
    return std::ranges::any_of (te::getAllTracks (edit), [&] (te::Track* track)
    {
        if (returnOn (*track) != nullptr && (track->isSolo (true) || (isSolo && isMeant (*track)))) return true;
        return ! isSolo && isMeant (*track) && modulation::isFollowed (*track);
    });
}
}
