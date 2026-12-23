#pragma once

#include "plugins/PluginLibrary.h"

namespace daw::ui
{
/** The search for installed plugins, which goes on while the list of devices is closed. Tells
    listeners about progress. */
class PluginScan final : public juce::ChangeBroadcaster, private juce::Timer
{
public:
    void start (tracktion::Engine&);
    bool isRunning() const                          { return scan != nullptr; }

    /** One line: what is being examined, or what was found. */
    juce::String status (int installedCount) const;

private:
    std::unique_ptr<plugins::Scan> scan;
    int failures = 0;

    void timerCallback() override                   { sendChangeMessage(); }
};
}
