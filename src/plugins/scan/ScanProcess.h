#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <chrono>

/** Plugins are examined in a second copy of this program, so that one which crashes or hangs
    can't take the application with it. */
namespace daw::plugins
{
/** In the second copy: true if the command line says that this is one. See startScanProcess(). */
bool becomeScanProcess (const juce::String& commandLine);

/** In the application: examines files one after another, in one process for as long as it survives. */
class Examiner
{
public:
    enum class Outcome { examined, crashed, hung, notStarted, stopped };

    struct Answer
    {
        Outcome outcome = Outcome::examined;
        std::vector<juce::PluginDescription> found;
        juce::String detail {};                 // why nothing was found, if that is known
    };

    Examiner();
    ~Examiner();

    /** Waits for the answer, on any thread. Whatever crashes is tried again in a process that has seen
        nothing else, because the plugin before it can be to blame. */
    Answer examine (const juce::String& format, const juce::String& fileOrId, std::chrono::milliseconds limit, const std::function<bool()>& shouldStop);

private:
    class Process;
    std::unique_ptr<Process> process;
    bool hasExaminedOthers = false;
};
}
