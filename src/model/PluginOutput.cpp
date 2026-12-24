#include "PluginOutput.h"

namespace daw
{
juce::ValueTree PluginOutput::createState (int device, int bus)
{
    return te::createValueTree (te::IDs::PLUGIN, te::IDs::type, xmlTypeName, ids::outputOf, device, ids::outputNumber, bus);
}

te::ExternalPlugin* PluginOutput::findPlugin() const
{
    for (auto* track : te::getAllTracks (edit))
        for (auto* plugin : track->pluginList)
            if (auto* external = dynamic_cast<te::ExternalPlugin*> (plugin); external != nullptr && Project::numberOf (external->state) == device()) return external;

    return nullptr;
}

te::Track* PluginOutput::findSourceTrack() const
{
    auto* plugin = findPlugin();
    return plugin != nullptr ? plugin->getOwnerTrack() : nullptr;
}

PluginOutput::Source PluginOutput::findSource() const
{
    auto* plugin = findPlugin();
    auto* instance = plugin != nullptr ? plugin->getAudioPluginInstance() : nullptr;
    if (instance == nullptr || bus() < 0 || bus() >= instance->getBusCount (false)) return {};

    Source source { plugin, 0, instance->getChannelCountOfBus (false, bus()) };
    for (int i = 0; i < bus(); ++i) source.firstChannel += instance->getChannelCountOfBus (false, i);
    return source;
}

namespace outputs
{
std::vector<Output> of (const te::ExternalPlugin& plugin)
{
    std::vector<Output> list;
    if (auto* instance = plugin.getAudioPluginInstance())
        for (int i = 0; i < instance->getBusCount (false); ++i)
            list.push_back ({ instance->getBus (false, i)->getName().toStdString(), instance->getChannelCountOfBus (false, i) });
    return list;
}

PluginOutput* playedBy (const te::Track& track)
{
    return track.pluginList.findFirstPluginOfType<PluginOutput>();
}

std::vector<PluginOutput*> takenFrom (const te::ExternalPlugin& plugin)
{
    std::vector<PluginOutput*> found;
    const int number = Project::numberOf (plugin.state);
    for (auto* track : te::getAudioTracks (plugin.edit))
        if (auto* output = playedBy (*track); output != nullptr && output->device() == number) found.push_back (output);
    return found;
}
}
}
