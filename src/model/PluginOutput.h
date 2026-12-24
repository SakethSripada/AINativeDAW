#pragma once

#include "model/Project.h"

namespace daw
{
/** On a track that plays one of the outputs of a plugin on another track, such as the snare of a drum
    machine. It is part of the track, not a device in its chain. The sound arrives while playback is
    built: see src/engine/OutputNodes.h. */
class PluginOutput final : public te::Plugin
{
public:
    static constexpr const char* xmlTypeName = "dawPluginOutput";

    explicit PluginOutput (te::PluginCreationInfo info) : Plugin (info) {}
    ~PluginOutput() override                                    { notifyListenersOfDeletion(); }

    static juce::ValueTree createState (int device, int bus);

    /** The plugin's device number, and which of its outputs, counted from 0 for the main one. */
    int device() const                                          { return state[ids::outputOf]; }
    int bus() const                                             { return state[ids::outputNumber]; }

    /** The plugin in question if it is loaded and has this output, and the output's first channel. */
    struct Source { te::ExternalPlugin* plugin = nullptr; int firstChannel = 0, numChannels = 0; };
    Source findSource() const;

    /** The track that the plugin is on, also when it isn't loaded. */
    te::Track* findSourceTrack() const;

    juce::String getName() const override                       { return "Plugin output"; }
    juce::String getPluginType() override                       { return xmlTypeName; }
    juce::String getSelectableDescription() override            { return getName(); }
    int getNumOutputChannelsGivenInputs (int) override          { return 2; }
    BusLayout getBusses() const override                        { return BusLayout::singleStereoInOut(); }
    bool producesAudioWhenNoAudioInput() override               { return true; }

    void initialise (const te::PluginInitialisationInfo&) override {}
    void deinitialise() override {}
    void applyToBuffer (const te::PluginRenderContext&) override {}

private:
    te::ExternalPlugin* findPlugin() const;
};

namespace outputs
{
/** An output of a plugin, for lists. */
struct Output { std::string name; int numChannels = 0; };

/** All outputs of a loaded plugin, the main one first. */
std::vector<Output> of (const te::ExternalPlugin&);

/** What a track plays, or null. */
PluginOutput* playedBy (const te::Track&);

/** The tracks that play outputs of this plugin. */
std::vector<PluginOutput*> takenFrom (const te::ExternalPlugin&);
}
}
