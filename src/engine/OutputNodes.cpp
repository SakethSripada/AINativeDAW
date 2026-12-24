#include "OutputNodes.h"
#include <tracktion_graph/tracktion_graph/tracktion_TestUtilities.h>
#include <tracktion_graph/tracktion_graph/tracktion_TestNodes.h>     // despite its name it has the engine's sends

namespace daw::outputs
{
namespace graph = te::graph;

namespace
{
/** Sends are found by number. Those of tracks are small and those of sidechains come from a hash of their own. */
int busOf (const te::ExternalPlugin& plugin)
{
    std::size_t hash = 0x6f75747075743173;
    te::hash_combine (hash, (std::size_t) plugin.itemID.getRawID());
    return (int) (hash & 0x7fffffff);
}

/** One or two channels of a plugin as stereo, without the notes that the plugin got. */
class ChannelsNode final : public graph::Node
{
public:
    ChannelsNode (std::unique_ptr<Node> source, int firstChannel, int channels) : input (std::move (source)), first (firstChannel), numChannels (channels) {}

    graph::NodeProperties getNodeProperties() override
    {
        auto properties = input->getNodeProperties();
        properties.hasMidi = false;
        properties.numberOfChannels = 2;
        if (properties.nodeID != 0) te::hash_combine (properties.nodeID, (std::size_t) first + 0x6f7574);
        return properties;
    }

    std::vector<Node*> getDirectInputNodes() override       { return { input.get() }; }
    bool isReadyToProcess() override                        { return input->hasProcessed(); }

    void process (ProcessContext& context) override
    {
        const auto source = input->getProcessedOutput().audio;

        for (int i = 0; i < 2; ++i)
            if (const int channel = first + std::min (i, numChannels - 1); channel < (int) source.getNumChannels())
                choc::buffer::copy (context.buffers.audio.getChannel ((choc::buffer::ChannelCount) i), source.getChannel ((choc::buffer::ChannelCount) channel));
    }

private:
    std::unique_ptr<Node> input;
    const int first, numChannels;
};
}

bool areUsed (te::Plugin& plugin)
{
    const auto* external = dynamic_cast<te::ExternalPlugin*> (&plugin);
    auto* instance = external != nullptr ? external->getAudioPluginInstance() : nullptr;
    return instance != nullptr && instance->getBusCount (false) > 1 && ! takenFrom (*external).empty();
}

std::unique_ptr<graph::Node> send (te::Plugin& plugin, std::unique_ptr<graph::Node> node)
{
    return graph::makeNode<graph::SendNode> (std::move (node), busOf (dynamic_cast<te::ExternalPlugin&> (plugin)));
}

std::unique_ptr<graph::Node> receive (te::Plugin& plugin, std::unique_ptr<graph::Node> input)
{
    const auto* output = dynamic_cast<const PluginOutput*> (&plugin);
    if (output == nullptr) return input;
    const auto source = output->findSource();
    if (source.plugin == nullptr || source.numChannels == 0) return input;

    auto arriving = graph::makeNode<graph::ReturnNode> (busOf (*source.plugin), std::make_optional ((std::size_t) plugin.itemID.getRawID()));
    auto channels = graph::makeNode<ChannelsNode> (std::move (arriving), source.firstChannel, source.numChannels);
    return graph::makeSummingNode ({ input.release(), channels.release() });
}
}
