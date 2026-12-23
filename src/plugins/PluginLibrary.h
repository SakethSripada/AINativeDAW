#pragma once

#include "base/Result.h"
#include <tracktion_engine/tracktion_engine.h>

/** Third-party plugins: finding them, and what is known about them without loading them. */
namespace daw::plugins
{
namespace te = tracktion;

/** Call first in main(). Plugins are examined in a second copy of this program, so one that
    crashes or hangs can't take the application with it. True means this is that copy: run
    the message loop, do nothing else, and it quits by itself. */
bool startScanProcess (const juce::String& commandLine);

/** Every plugin that was found, sorted by name. One entry for each product: VST3 is used
    before AudioUnit when both are installed. */
std::vector<juce::PluginDescription> installed (te::Engine&);

/** Accepts any part of the name that fits only one plugin, with or without the maker:
    "serum 2", "valhalla room". */
Result<juce::PluginDescription> find (te::Engine&, std::string_view name);

struct ScanOptions
{
    juce::FileSearchPath folders;                       // as well as the usual ones
    bool includeUsualFolders = true;
    bool retryFailed = false;                           // plugins that failed are otherwise skipped until they change
};

struct ScanProgress
{
    float done = 0;                                     // 0 to 1
    juce::String current;                               // the plugin being examined
};

/** Looks for new and updated plugins, and returns the files that failed. It blocks, for
    minutes on a machine with many plugins, so the application uses Scan instead. */
juce::StringArray scan (te::Engine&, const ScanOptions&, const std::function<void (ScanProgress)>& onProgress = {},
                        const std::function<bool()>& shouldStop = {});

/** Scans on a background thread. */
class Scan final : private juce::Thread
{
public:
    /** The callback comes on the message thread with the files that failed. */
    Scan (te::Engine&, const ScanOptions&, std::function<void (juce::StringArray failed)> onFinished);

    /** Stops the scan. The callback isn't called after this. */
    ~Scan() override;

    ScanProgress progress() const;

private:
    te::Engine& engine;
    const ScanOptions options;
    std::function<void (juce::StringArray)> onFinished;
    std::shared_ptr<bool> isAlive = std::make_shared<bool> (true);      // message thread only

    mutable std::mutex mutex;
    ScanProgress state;

    void run() override;
};
}
