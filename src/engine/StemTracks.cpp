#include "StemTracks.h"
#include "model/Ids.h"
#include "model/PluginOutput.h"
#include "model/SoloedReturns.h"
#include "modulation/Modulator.h"

namespace daw
{
namespace
{
/** A track that only works behind a solo, for a sidechain or a soloed return, sends nothing else in the mix. */
bool isSending (te::AuxSendPlugin& send)
{
    const auto* from = send.getOwnerTrack();
    return from != nullptr && (from->shouldBePlayed() || solo::feedsSoloedReturn (send));
}
}

StemTracks::StemTracks (const std::vector<te::Track*>& targets)
{
    std::set<te::Track*> included;
    auto pending = targets;

    while (! pending.empty())
    {
        auto* track = pending.back();
        pending.pop_back();
        if (! included.insert (track).second) continue;
        if (auto* group = track->getParentFolderTrack()) pending.push_back (group);
        addSourcesOf (*track, pending);
    }

    const auto isTarget = [&] (te::Track* track) { return std::ranges::find (targets, track) != targets.end(); };
    const auto holdsTarget = [&] (const te::Track& track) { return std::ranges::any_of (targets, [&] (auto* target) { return target->isAChildOf (track); }); };

    for (auto* track : included)
    {
        const auto* group = track->getParentFolderTrack();
        const bool isHeard = isTarget (track) || holdsTarget (*track);
        const bool isOutermost = group == nullptr || holdsTarget (*group);

        if (isHeard || ! isOutermost)
        {
            heardTracks.add (track->itemID);
        }
        else if (dynamic_cast<te::AudioTrack*> (track) != nullptr)
        {
            mutedTracks.add (track->itemID);
            for (auto* send : track->pluginList.getPluginsOfType<te::AuxSendPlugin>()) if (isSending (*send)) sends.push_back (send->state.setProperty (ids::sendsMuted, true, nullptr));
        }
        else
        {
            // Muting a group mutes the tracks in it, and then its sends have nothing to send.
            heardTracks.add (track->itemID);
            auto silencer = track->edit.getPluginCache().createNewPlugin (te::VolumeAndPanPlugin::xmlTypeName, {});
            track->pluginList.insertPlugin (silencer, -1, nullptr);
            dynamic_cast<te::VolumeAndPanPlugin&> (*silencer).setSliderPos (0.0f);
            silencers.push_back (std::move (silencer));
        }
    }
}

StemTracks::~StemTracks()
{
    for (auto& silencer : silencers) silencer->deleteFromParent();
    for (auto& send : sends) send.removeProperty (ids::sendsMuted, nullptr);
}

void StemTracks::addSourcesOf (te::Track& track, std::vector<te::Track*>& found)
{
    const auto add = [&] (te::Track* source, bool evenIfMuted = false)
    {
        // One that the user has muted feeds nothing in the mix either, except with its plugins' other outputs.
        if (source == nullptr || ! (evenIfMuted || source->shouldBePlayed() || source->processAudioNodesWhileMuted())) return;
        found.push_back (source);
        for (auto* child : source->getAllSubTracks (true)) found.push_back (child);
    };

    for (auto* plugin : track.pluginList)
    {
        if (plugin->getSidechainSourceID().isValid()) add (te::findTrackForID (track.edit, plugin->getSidechainSourceID()));

        if (const auto* output = dynamic_cast<PluginOutput*> (plugin))
            add (output->findSourceTrack(), true);

        for (auto& follower : modulation::followersOf (*plugin))
            if (auto* source = te::findTrackForID (track.edit, follower->sourceTrack()); source != &track) add (source);

        if (const auto* receiver = dynamic_cast<te::AuxReturnPlugin*> (plugin))
            for (auto* other : te::getAllTracks (track.edit))
                for (auto* send : other->pluginList.getPluginsOfType<te::AuxSendPlugin>())
                    if (send->getBusNumber() == receiver->busNumber && isSending (*send)) add (other);
    }
}
}
