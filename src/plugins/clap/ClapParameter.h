#pragma once

#include "ClapHost.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace daw::plugins::clap
{
/** One value of a plugin, from 0 to 1 as everywhere in the engine. */
class ClapParameter final : public juce::HostedAudioProcessorParameter
{
public:
    /** Whoever sends changes to the plugin. */
    struct Owner
    {
        virtual ~Owner() = default;
        virtual void parameterWasSet (int index) = 0;       // from any thread
    };

    ClapParameter (const ClapHost&, Owner&, const clap_param_info&, juce::String shownName);

    const clap_param_info info;

    float getValue() const override                     { return position; }
    void setValue (float) override;
    float getDefaultValue() const override              { return toPosition (info.default_value); }
    juce::String getName (int length) const override    { return name.substring (0, length); }
    juce::String getLabel() const override              { return {}; }
    juce::String getText (float, int length) const override;
    float getValueForText (const juce::String&) const override;
    juce::String getParameterID() const override        { return juce::String (info.id); }

    bool isAutomatable() const override                 { return (info.flags & CLAP_PARAM_IS_AUTOMATABLE) != 0 && (info.flags & CLAP_PARAM_IS_READONLY) == 0; }
    bool isDiscrete() const override                    { return (info.flags & CLAP_PARAM_IS_STEPPED) != 0; }
    bool isBoolean() const override                     { return isDiscrete() && info.max_value - info.min_value == 1.0; }
    int getNumSteps() const override                    { return isDiscrete() ? juce::roundToInt (info.max_value - info.min_value) + 1 : HostedAudioProcessorParameter::getNumSteps(); }

    /** The value in the plugin's own terms. */
    double plainValue() const                           { return toPlain (position); }
    void takeFromPlugin (double plain)                  { position = toPosition (plain); }

private:
    const ClapHost& host;
    Owner& owner;
    const juce::String name;
    std::atomic<float> position;

    float toPosition (double plain) const;
    double toPlain (float) const;
};
}
