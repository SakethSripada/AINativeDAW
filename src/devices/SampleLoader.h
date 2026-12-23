#pragma once

#include "base/Result.h"
#include "dsp/Processor.h"
#include "dsp/sample/SampleBuffer.h"
#include <condition_variable>
#include <functional>
#include <juce_audio_formats/juce_audio_formats.h>
#include <mutex>

/** Reading audio files into memory for the instruments that play them. */
namespace daw::devices
{
using SamplePtr = std::shared_ptr<const dsp::SampleBuffer>;

/** For work that takes a while, such as reading files. */
juce::ThreadPool& loaderThreads();

/** Quick: reads only the header. The error says what is wrong with the file. */
Status checkSampleFile (const juce::File&);

/** Any thread. Files that are already in memory are shared rather than read again. */
Result<SamplePtr> readSampleFile (const juce::File&);

/** Loads one device's sample in the background. Loading another replaces it, and results
    that arrive late are dropped. */
class SampleLoader
{
public:
    /** Turns a sample into what the device plays, on a worker thread, and returns a function
        that installs it. The sample is null when the device should play nothing. */
    using Install = std::function<void (dsp::Processor&)>;
    using Prepare = Install (*) (SamplePtr);

    /** The device must outlive the loader. */
    SampleLoader (dsp::Processor&, Prepare);
    ~SampleLoader();

    void load (const juce::File&);
    void clear();

    enum class State { empty, loading, ready, failed };
    State state() const;
    std::string error() const;

    /** The sample now in use, for drawing. */
    SamplePtr current() const;

    /** For rendering, which must not start before the sample is there. */
    void waitUntilLoaded() const;

private:
    struct Shared
    {
        mutable std::mutex mutex;
        mutable std::condition_variable finished;
        dsp::Processor* device = nullptr;               // null once the loader is gone
        int generation = 0;                             // of the newest request
        State state = State::empty;
        std::string error;
        SamplePtr sample;
    };

    const Prepare prepare;
    std::shared_ptr<Shared> shared = std::make_shared<Shared>();
    int begin (State);
};
}
