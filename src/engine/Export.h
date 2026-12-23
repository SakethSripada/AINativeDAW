#pragma once

#include "model/Project.h"

namespace daw
{
struct ExportOptions
{
    juce::File file;                                    // .wav, .aiff or .flac
    int bitDepth = 24;                                  // 16 is dithered; 32 is floating point
    double sampleRate = 48000;
    std::optional<std::pair<notation::Ticks, notation::Ticks>> range;   // the whole song otherwise
    double longestTailSeconds = 10;                     // ends sooner once it is silent
    bool allowMissingSamples = false;
};

/** Renders a project to an audio file. It works on a copy, so playback and editing go on
    while it runs. */
class Export : private juce::Thread
{
public:
    /** Message thread. Fails at once if the options can't work. */
    static Result<std::unique_ptr<Export>> create (const Project&, const ExportOptions&);
    ~Export() override;

    /** Renders on another thread. The message loop has to keep running. The callback comes
        on the message thread, unless the export is deleted first, which cancels it. */
    void start (std::function<void (Status)> callback);

    /** Renders before returning. For programs without a message loop. */
    Status renderNow();

    float progress() const                              { return progressValue; }
    void cancel()                                       { isCancelled = true; }

private:
    struct Reversed { juce::File source; std::unique_ptr<juce::TemporaryFile> result; };

    Export (std::unique_ptr<Project>, const ExportOptions&, std::vector<Reversed>);

    ExportOptions options;
    std::unique_ptr<Project> copy;
    std::atomic<float> progressValue { 0 };
    std::atomic<bool> isCancelled { false };
    std::shared_ptr<bool> isAlive = std::make_shared<bool> (true);      // message thread only
    std::unique_ptr<te::Edit::ScopedRenderStatus> renderStatus;
    std::unique_ptr<juce::TemporaryFile> temporary;
    std::vector<Reversed> reversed;
    std::unique_ptr<te::Renderer::RenderTask> task;
    std::function<void (Status)> onFinished;

    static void useReversedFiles (juce::ValueTree, std::vector<Reversed>&);
    Status writeReversedFiles();
    void makeTask();
    void run() override;
};
}
