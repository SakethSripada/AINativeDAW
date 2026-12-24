#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace daw::plugins
{
namespace te = tracktion;

/** Notes down on the disk which plugin is being loaded, for as long as this exists. If the program ends
    meanwhile, the next one finds the note and knows which plugin it was. Message thread. */
class LoadGuard
{
public:
    LoadGuard (te::Engine&, const juce::PluginDescription&);
    ~LoadGuard();

    /** What programs that have ended were loading at the time. Each is only told once. */
    static std::vector<juce::PluginDescription> takeCulprits (te::Engine&);

private:
    juce::File note;

    LoadGuard (const LoadGuard&) = delete;
    LoadGuard& operator= (const LoadGuard&) = delete;
};
}
