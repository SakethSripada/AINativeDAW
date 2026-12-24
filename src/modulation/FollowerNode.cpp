#include "FollowerNode.h"

namespace daw::modulation
{
namespace graph = te::graph;

namespace
{
/** Another track's sound, moved behind the channels of the device's own, and without its notes. */
class SideNode final : public graph::Node
{
public:
    SideNode (std::unique_ptr<Node> source, int channelsBefore) : input (std::move (source)), first (channelsBefore) {}

    graph::NodeProperties getNodeProperties() override
    {
        auto properties = input->getNodeProperties();
        properties.hasMidi = false;
        properties.numberOfChannels = first + 2;
        if (properties.nodeID != 0) te::hash_combine (properties.nodeID, (std::size_t) first);
        return properties;
    }

    std::vector<Node*> getDirectInputNodes() override       { return { input.get() }; }
    bool isReadyToProcess() override                        { return input->hasProcessed(); }

    void process (ProcessContext& context) override
    {
        const auto source = input->getProcessedOutput().audio;
        const auto numChannels = source.getNumChannels();
        if (numChannels == 0) return;

        for (choc::buffer::ChannelCount i = 0; i < 2; ++i)
            choc::buffer::copy (context.buffers.audio.getChannel ((choc::buffer::ChannelCount) first + i), source.getChannel (std::min (i, numChannels - 1)));
    }

private:
    std::unique_ptr<Node> input;
    const int first;
};

/** Passes its first channels and the notes on, and lets a follower listen. */
class FollowerNode final : public graph::Node
{
public:
    FollowerNode (std::unique_ptr<Node> source, int numChannelsToPass, bool hearsOther, Modulator::Ptr m, te::Plugin& target, graph::PlayHeadState& p)
        : input (std::move (source)), numChannels (numChannelsToPass), firstHeard (hearsOther ? numChannelsToPass : 0),
          modulator (std::move (m)), device (target.itemID), tap (modulator->tapFor (target)), playHead (p.playHead)
    {
        setOptimisations ({ graph::ClearBuffers::no, graph::AllocateAudioBuffer::no });
    }

    graph::NodeProperties getNodeProperties() override
    {
        auto properties = input->getNodeProperties();
        properties.numberOfChannels = numChannels;
        if (properties.nodeID != 0) te::hash_combine (properties.nodeID, (std::size_t) modulator->itemID.getRawID());
        return properties;
    }

    std::vector<Node*> getDirectInputNodes() override       { return { input.get() }; }
    bool isReadyToProcess() override                        { return input->hasProcessed(); }

    void prepareToPlay (const graph::PlaybackInitialisationInfo& info) override
    {
        latency = input->getNodeProperties().latencyNumSamples;
        tap->prepare (info.sampleRate);
    }

    void process (ProcessContext& context) override
    {
        const juce::ScopedNoDenormals noDenormals;
        auto source = input->getProcessedOutput();
        setAudioOutput (input.get(), source.audio.getFirstChannels ((choc::buffer::ChannelCount) numChannels));

        if (input->numOutputNodes == 1) context.buffers.midi.swapWith (source.midi);
        else                            context.buffers.midi.copyFrom (source.midi);

        const auto available = (int) source.audio.getNumChannels();
        if (available <= firstHeard) return;

        const auto* left = source.audio.getChannel ((choc::buffer::ChannelCount) firstHeard).data.data;
        const auto* right = source.audio.getChannel ((choc::buffer::ChannelCount) std::min (available - 1, firstHeard + 1)).data.data;
        const auto position = playHead.referenceSamplePositionToTimelinePosition (context.referenceSampleRange.getStart()) - latency;

        tap->process (left, right, (int) source.audio.getNumFrames(), position, playHead.isPlaying(),
                      [this] (std::int64_t sample) { return modulator->followerSettingsAt (te::TimePosition::fromSamples (sample, tap->rate()), device); });
    }

private:
    std::unique_ptr<Node> input;
    const int numChannels, firstHeard;
    int latency = 0;
    const Modulator::Ptr modulator;
    const te::EditItemID device;
    const std::shared_ptr<FollowerTap> tap;
    graph::PlayHead& playHead;
};
}

std::unique_ptr<graph::Node> tapInput (te::Plugin& plugin, std::unique_ptr<graph::Node> input, graph::PlayHeadState& playHead,
                                       bool isForRendering, const te::EngineBehaviour::SoundOfTrack& soundOf)
{
    for (auto& follower : followersOf (plugin))
    {
        const int numChannels = input->getNodeProperties().numberOfChannels;
        const auto source = follower->sourceTrack();
        const bool hearsOther = source != homeOf (plugin);

        if (hearsOther)
            input = graph::makeSummingNode ({ input.release(), std::make_unique<SideNode> (soundOf (source, follower->itemID), numChannels).release() });

        input = graph::makeNode<FollowerNode> (std::move (input), numChannels, hearsOther, follower, plugin, playHead);
        if (isForRendering) follower->tapFor (plugin)->forget();
    }

    return input;
}
}
