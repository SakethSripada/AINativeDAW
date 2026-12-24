#include "SoloedReturns.h"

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
        if (track->isSolo (false))
            if (const auto* bus = returnOn (*track); bus != nullptr && bus->busNumber == send.getBusNumber()) return true;
    return false;
}

bool feedsSoloedReturn (te::Track& track)
{
    for (auto* send : track.pluginList.getPluginsOfType<te::AuxSendPlugin>()) if (feedsSoloedReturn (*send)) return true;
    return false;
}

bool concernsReturns (te::Edit& edit, const juce::ValueTree& state)
{
    for (auto* track : te::getAllTracks (edit))
        if ((track->state == state || track->isSolo (false)) && returnOn (*track) != nullptr) return true;
    return false;
}
}
