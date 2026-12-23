#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <map>

namespace daw::ui
{
/** The lowest and highest sample in every stretch of a file, at a few sizes, so that any zoom
    is drawn from a few values per pixel. All channels are taken together. */
class Waveform
{
public:
    struct Peak { juce::int8 low = 0, high = 0; };          // 127 is full scale

    /** Reads the whole file, which takes a while. Empty if it can't be read or is told to stop. */
    static std::shared_ptr<const Waveform> read (const juce::File&, const std::function<bool()>& shouldStop = {});

    double seconds() const          { return duration; }

    /** The peak of a part of the file, both in seconds. */
    Peak between (double from, double to) const;

private:
    static constexpr int numLevels = 3, finest = 64, step = 8;      // 64, 512 and 4096 samples

    double sampleRate = 0, duration = 0;
    std::array<std::vector<Peak>, numLevels> levels;
};

/** Reads waveforms in the background and keeps the ones used last. Message thread only. */
class Waveforms : private juce::AsyncUpdater
{
public:
    enum class State { loading, ready, unreadable };
    struct Entry { State state = State::loading; std::shared_ptr<const Waveform> waveform; };

    Waveforms() = default;
    ~Waveforms() override;

    std::function<void()> onLoaded;

    /** What is known now. The first time, reading starts and onLoaded says when there is more. */
    Entry get (const juce::File&);

    void waitUntilLoaded();                                 // for tests and pictures

private:
    struct Job;
    struct Kept { Entry entry; juce::uint32 lastUsed = 0; };
    static constexpr std::size_t mostKept = 400;            // about 100 MB if all are ten minutes long

    std::map<juce::String, Kept> files;
    juce::uint32 useCount = 0;
    juce::CriticalSection lock;                             // of finished only
    std::vector<std::pair<juce::String, std::shared_ptr<const Waveform>>> finished;
    juce::ThreadPool pool { juce::ThreadPoolOptions().withNumberOfThreads (1).withThreadName ("Waveforms").withDesiredThreadPriority (juce::Thread::Priority::low) };

    void collect();
    void handleAsyncUpdate() override;
};
}
