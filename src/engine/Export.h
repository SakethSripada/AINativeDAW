#pragma once

#include "engine/RenderedAudio.h"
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

    enum class Level
    {
        asMixed,
        fullPeak,
        streaming,
        headroom            // as mixed, but all files turned down by one amount if a true peak is above the headroom
    };

    juce::File file;                                    // .wav, .aiff or .flac; names the mix
    int bitDepth = 24;                                  // 16 is dithered; 32 is floating point
    double sampleRate = 48000;
    std::optional<std::pair<notation::Ticks, notation::Ticks>> range;   // the whole song otherwise
    Files files = Files::mix;
    Ending ending = Ending::ring;
    Level level = Level::asMixed;                       // tracks keep theirs, except for headroom

    bool allowMissingSamples = false;

    static constexpr float peakDecibels = -0.3f, streamingLoudness = -14.0f, streamingPeak = -1.0f, headroomPeak = -1.0f;
};

/** What an exported file couldn't hold, because its numbers end at 0 dB. */
struct Clipping
{
    juce::File file;
    float over = 0;                                     // decibels, of the highest true peak
    int places = 0;                                     // stretches of time, with more than a moment between them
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
    void cancel()                                       { isCanceled = true; }

    const ExportOptions& settings() const               { return options; }

    /** What was written: the mix if there is one, then the tracks. For once it has finished. */
    const std::vector<juce::File>& files() const        { return written; }

    /** The files that peaks were cut off in, in the same order. */
    const std::vector<Clipping>& clipped() const        { return clippings; }

    /** The length of the files. */
    double seconds() const                              { return length; }

private:
    Export (std::unique_ptr<Project>, const ExportOptions&, ReversedFiles);

    ExportOptions options;
    ReversedFiles reversed;                             // before the copy, which plays them
    std::unique_ptr<Project> copy;
    std::unique_ptr<te::Edit::ScopedRenderStatus> renderStatus;
    std::vector<juce::File> written;
    std::vector<Clipping> clippings;
    double length = 0;

    /** Rendered, but not yet in the file that was asked for. */
    struct Waiting
    {
        std::unique_ptr<juce::TemporaryFile> audio;
        juce::File destination;
        rendered::Reading reading;
    };
    std::vector<Waiting> waiting;
    std::atomic<float> passProgress { 0 };              // of the file that is being rendered
    std::atomic<int> passesDone { 0 }, passes { 1 };
    std::atomic<bool> isCanceled { false };
    std::shared_ptr<bool> isAlive = std::make_shared<bool> (true);      // message thread only
    std::function<void (Status)> onFinished;

    te::RenderSpecification specification() const;
    std::vector<te::Track*> audibleTracks() const;
    Status renderTracks (te::TimeRange);
    Status renderLeveled (te::RenderSpecification);
    Status renderPlain (te::RenderSpecification, const juce::File& destination, te::Track* only = nullptr);
    Status writeWaiting();

    /** Returns the loudest sample, as a factor. Given a track, renders that one alone. */
    Result<float> render (te::RenderSpecification, const juce::File& destination, te::Track* only = nullptr);

    void run() override;
};
}
