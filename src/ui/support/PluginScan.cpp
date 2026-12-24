#include "PluginScan.h"
#include "commands/PluginCommands.h"

namespace daw::ui
{
void PluginScan::start (tracktion::Engine& engine)
{
    if (isRunning()) return;
    failures = 0;

    scan = std::make_unique<plugins::Scan> (engine, plugins::ScanOptions(), [this, &engine] (juce::StringArray failed)
    {
        failures = failed.size();
        library::Catalog::get().setPlugins (commands::pluginSounds (engine));
        stopTimer();

        // The scan is what is calling, so it goes afterward.
        juce::MessageManager::callAsync ([old = std::shared_ptr<plugins::Scan> (std::move (scan))] {});
        sendChangeMessage();
    });

    startTimerHz (5);
    sendChangeMessage();
}

juce::String PluginScan::status (int installedCount) const
{
    if (scan != nullptr)
    {
        const auto now = scan->progress();
        return juce::String (juce::roundToInt (now.done * 100.0f)) + "% " + juce::File::createFileWithoutCheckingPath (now.current).getFileNameWithoutExtension();
    }

    const auto found = installedCount == 0 ? juce::String ("No plugins found yet") : juce::String (installedCount) + (installedCount == 1 ? " plugin" : " plugins");
    return failures == 0 ? found : found + ", " + juce::String (failures) + " failed";
}
}
