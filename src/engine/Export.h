#pragma once

#include "engine/ReversedFiles.h"
#include "model/Project.h"

namespace daw
{
struct ExportOptions
{
    enum class Files
    {
        mix,
        tracks,             // one for each track that is heard, in a folder beside where the mix would go
        both
    };

    enum class Ending
    {
        ring,               // goes on until it is silent
        cut,                // stops where the range does
        wrap                // what rings on is mixed into the start, so the file repeats without a seam
    };

    enum class Level { asMixed, fullPeak, streaming };

    juce::File file;                                    // .wav, .aiff or .flac; names the mix
    int bitDepth = 24;                                  // 16 is dithered; 32 is floating point
    double sampleRate = 48000;
    std::optional<std::pair<notation::Ticks, notation::Ticks>> range;   // the whole song otherwise
    Files files = Files::mix;
    Ending ending = Ending::ring;
    Level level = Level::asMixed;                       // of the mix; tracks keep their balance

    bool allowMissingSamples = false;

    static constexpr float peakDecibels = -0.3f, streamingLoudness = -14.0f, streamingPeak = -1.0f;
};

/** Renders a project to audio files. It works on a copy, so playback and editing go on while
    it runs. */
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

    /** The copy, for adding what should run along before it starts. */
    Project& renderedProject()                          { return *copy; }

    float progress() const;
    void cancel()                                       { isCancelled = true; }

    const ExportOptions& settings() const               { return options; }

    /** What was written: the mix if there is one, then the tracks. For once it has finished. */
    const std::vector<juce::File>& files() const        { return written; }

private:
    Export (std::unique_ptr<Project>, const ExportOptions&, ReversedFiles);

    ExportOptions options;
    ReversedFiles reversed;                             // before the copy, which plays them
    std::unique_ptr<Project> copy;
    std::unique_ptr<te::Edit::ScopedRenderStatus> renderStatus;
    std::vector<juce::File> written;
    std::atomic<float> passProgress { 0 };              // of the file that is being rendered
    std::atomic<int> passesDone { 0 }, passes { 1 };
    std::atomic<bool> isCancelled { false };
    std::shared_ptr<bool> isAlive = std::make_shared<bool> (true);      // message thread only
    std::function<void (Status)> onFinished;

    te::RenderSpecification specification() const;
    std::vector<te::Track*> audibleTracks() const;
    Status renderTracks (te::TimeRange);

    /** Returns the loudest sample, as a factor. Given a track, renders that one alone. */
    Result<float> render (te::RenderSpecification, const juce::File& destination, te::Track* only = nullptr);

    void run() override;
};
}
