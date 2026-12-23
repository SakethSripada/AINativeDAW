#pragma once

#include "commands/AutomationCommands.h"
#include "dsp/Processor.h"
#include <juce_core/juce_core.h>

namespace daw::ui
{
using notation::Ticks;
using commands::AutomationPoint;

/** Something that can be automated: t3.vol, d2.cutoff. */
struct AutomationKey
{
    Ref ref;
    std::string property;

    bool operator== (const AutomationKey& other) const      { return ref == other.ref && property == other.property; }
};

/** A curve in the project. */
struct AutomationItem
{
    AutomationKey key;
    int channel = 0;                            // the track it is heard on, or masterChannel
    juce::String name;                          // "Level", "Filter, Cutoff"
    std::vector<AutomationPoint> points;        // by time, never empty
};

/** Every curve on a channel, those of its devices and sends included. */
std::vector<AutomationItem> readAutomation (const Project&, int channel);
juce::String automationName (const Project&, const AutomationKey&);

/** A value that can be automated, for reading and writing it as text. Looks the engine's object
    up when made, so make one for each use and don't keep it. */
class AutomatedValue
{
public:
    static std::optional<AutomatedValue> find (const Project&, const AutomationKey&);

    juce::String textFor (float level) const;
    Result<float> levelFor (const juce::String&) const;
    float level() const;                        // where it is now, playing or not
    bool isStepped() const                      { return stepped; }

private:
    commands::PropertyInfo property;
    te::AutomatableParameter::Ptr parameter;
    bool stepped = false;

    const dsp::ParameterInfo* info() const;
};

/** The values that can be automated on a channel, by the device they are on. */
struct AutomationChoices
{
    struct Choice { AutomationKey key; juce::String name; };
    struct Device { juce::String name; std::vector<Choice> values; };

    std::vector<Choice> channel;                // its level, pan and sends
    std::vector<Device> devices;
};

AutomationChoices automationChoices (const Project&, int channel);

/** The curve somewhere between two neighbouring points, from 0 to 1 of the way, as it plays. */
float levelBetween (const AutomationPoint& from, const AutomationPoint& to, double fraction);

/** The whole curve at one time. */
float levelAt (const std::vector<AutomationPoint>&, Ticks);
}
