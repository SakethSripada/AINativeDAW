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

    /** What is done to the level of all files, by one amount so that tracks still add up to the mix. Nothing is limited:
        true peaks end up no higher than the ceiling, even if a loudness isn't reached then. */
    enum class Level
    {
        asMixed,
        fullPeak,           // the highest peak at the ceiling
        loudness,           // the mix at a loudness
        headroom            // turned down only if a peak is above the ceiling
    };

    juce::File file;                                    // .wav, .aiff, .flac or .mp3; names the mix
    int bitDepth = 24;                                  // 16 is dithered; 32 is floating point. MP3 has none
    int bitRate = 320;                                  // of MP3, in kilobits per second: one of Mp3Format's
    double sampleRate = 48000;
    std::optional<std::pair<notation::Ticks, notation::Ticks>> range;   // the whole song otherwise
    Files files = Files::mix;
    Ending ending = Ending::ring;
    Level level = Level::asMixed;
    float loudness = -14.0f;                            // LUFS over the whole mix, for that level

    bool allowMissingSamples = false;

    bool isMp3() const                                  { return file.hasFileExtension (".mp3"); }

    static constexpr float ceiling = -1.0f;             // decibels, of true peaks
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

    /** The integrated loudness of the mix as it was written, if there is one and it is long enough to tell. */
    std::optional<float> loudness() const               { return mixLoudness; }

    /** By how many decibels it is quieter than what was asked for, because of its peaks. */
    float missingLoudness() const                       { return missing; }

    /** True if a loudness was asked for and there was none to go by: no mix, or one that is too short or too quiet. */
    bool lacksLoudness() const                          { return isUnmeasured; }

private:
    Export (std::unique_ptr<Project>, const ExportOptions&, ReversedFiles);

    ExportOptions options;
    ReversedFiles reversed;                             // before the copy, which plays them
    std::unique_ptr<Project> copy;
    std::unique_ptr<te::Edit::ScopedRenderStatus> renderStatus;
    std::vector<juce::File> written;
    std::vector<Clipping> clippings;
    double length = 0;
    std::optional<float> mixLoudness;
    float missing = 0;
    bool isUnmeasured = false;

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
    Status renderFile (te::RenderSpecification, const juce::File& destination, te::Track* only = nullptr);
    float gainForAll();
    Status writeWaiting();

    /** Returns the loudest sample, as a factor. Given a track, renders that one alone. */
    Result<float> render (te::RenderSpecification, const juce::File& destination, te::Track* only = nullptr);

    void run() override;
};
}
