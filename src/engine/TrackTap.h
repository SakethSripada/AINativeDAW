#pragma once

#include "dsp/analysis/SoundMeasurement.h"
#include "model/Project.h"

namespace daw
{
/** Measures what a track puts out while its project is rendered. Added at the end of the track's
    devices, in copies made for measuring only: it allocates while it runs. */
class TrackTap final : public te::Plugin
{
public:
    static constexpr const char* xmlTypeName = "trackTap";
    static const char* getPluginName()                          { return "Track tap"; }

    explicit TrackTap (te::PluginCreationInfo info) : Plugin (info) {}
    ~TrackTap() override                                        { notifyListenersOfDeletion(); }

    /** What comes before this isn't part of the measurement. A render starts a little earlier. */
    void setStart (te::TimePosition t)                          { start = t; }

    dsp::SoundMeasurement& measurement()                        { return measured; }

    juce::String getName() const override                       { return getPluginName(); }
    juce::String getPluginType() override                       { return xmlTypeName; }
    juce::String getSelectableDescription() override            { return getPluginName(); }
    int getNumOutputChannelsGivenInputs (int inputs) override   { return inputs; }
    BusLayout getBusses() const override                        { return BusLayout::singlePassThrough(); }

    void initialise (const te::PluginInitialisationInfo& info) override     { measured.prepare (info.sampleRate); }
    void deinitialise() override {}

    void applyToBuffer (const te::PluginRenderContext& c) override
    {
        if (c.destBuffer == nullptr || ! c.isPlaying || c.editTime.getStart() < start - te::TimeDuration::fromSeconds (0.0001)) return;
        const auto& buffer = *c.destBuffer;
        measured.process (buffer.getReadPointer (0, c.bufferStartSample), buffer.getReadPointer (buffer.getNumChannels() > 1 ? 1 : 0, c.bufferStartSample), c.bufferNumSamples);
    }

private:
    te::TimePosition start;
    dsp::SoundMeasurement measured;
};
}
