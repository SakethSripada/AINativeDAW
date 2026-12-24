#include "SampleLoader.h"
#include <map>
#include <juce_events/juce_events.h>

namespace daw::devices
{
namespace
{
constexpr double longestMinutes = 10;

/** Ends with JUCE, before the tables and caches that its jobs use: those are made when first needed,
    so after a static pool, and would go before it. */
struct Workers final : juce::DeletedAtShutdown
{
    ~Workers() override     { clearSingletonInstance(); }
    JUCE_DECLARE_SINGLETON_INLINE (Workers, false)

    juce::ThreadPool pool { juce::ThreadPoolOptions().withNumberOfThreads (2).withThreadName ("Loader") };
};

/** Samples in memory, by file and modification time. Weak, so unused ones go. */
struct Cache
{
    std::mutex mutex;
    std::map<std::pair<juce::String, juce::int64>, std::weak_ptr<const dsp::SampleBuffer>> samples;
};

Cache& cache()
{
    static Cache c;
    return c;
}

std::unique_ptr<juce::AudioFormatReader> openFile (const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    return std::unique_ptr<juce::AudioFormatReader> (formats.createReaderFor (file));
}

Status checkReader (const juce::File& file, const juce::AudioFormatReader* reader)
{
    const auto name = "'" + file.getFileName().toStdString() + "'";
    if (! file.existsAsFile())                                      return Error { "there is no file " + file.getFullPathName().toStdString() };
    if (reader == nullptr)                                          return Error { name + " is not an audio file that can be read" };
    if (reader->lengthInSamples <= 0 || reader->sampleRate <= 0)    return Error { name + " has no audio in it" };

    if ((double) reader->lengthInSamples > reader->sampleRate * 60.0 * longestMinutes)
        return Error { name + " is longer than " + std::to_string ((int) longestMinutes) + " minutes; put it on an audio track instead" };

    return Ok {};
}
}

juce::ThreadPool& loaderThreads()
{
    return Workers::getInstance()->pool;
}

Status checkSampleFile (const juce::File& file)
{
    return checkReader (file, openFile (file).get());
}

Result<SamplePtr> readSampleFile (const juce::File& file)
{
    const std::pair key { file.getFullPathName(), file.getLastModificationTime().toMilliseconds() };

    {
        const std::scoped_lock hold (cache().mutex);
        std::erase_if (cache().samples, [] (auto& entry) { return entry.second.expired(); });
        if (const auto found = cache().samples.find (key); found != cache().samples.end())
            if (auto sample = found->second.lock()) return sample;
    }

    const auto reader = openFile (file);
    if (auto status = checkReader (file, reader.get()); ! status) return status.error();

    juce::AudioBuffer<float> audio (juce::jlimit (1, 2, (int) reader->numChannels), (int) reader->lengthInSamples);
    if (! reader->read (&audio, 0, audio.getNumSamples(), 0, true, audio.getNumChannels() > 1))
        return Error { "'" + file.getFileName().toStdString() + "' could not be read to the end" };

    const auto channel = [&] (int c) { return std::span (audio.getReadPointer (c), (std::size_t) audio.getNumSamples()); };
    auto sample = dsp::SampleBuffer::create (channel (0), audio.getNumChannels() > 1 ? channel (1) : std::span<const float> {}, reader->sampleRate);

    const std::scoped_lock hold (cache().mutex);
    cache().samples[key] = sample;
    return sample;
}

//==============================================================================
SampleLoader::SampleLoader (dsp::Processor& device, Prepare p) : prepare (p)
{
    shared->device = &device;
}

SampleLoader::~SampleLoader()
{
    const std::scoped_lock hold (shared->mutex);        // waits for an install that is running
    shared->device = nullptr;
}

int SampleLoader::begin (State state)
{
    const std::scoped_lock hold (shared->mutex);
    shared->state = state;
    shared->error.clear();
    shared->sample = nullptr;
    shared->finished.notify_all();
    return ++shared->generation;
}

void SampleLoader::clear()
{
    begin (State::empty);
    const std::scoped_lock hold (shared->mutex);
    prepare (nullptr) (*shared->device);
}

void SampleLoader::load (const juce::File& file)
{
    loaderThreads().addJob ([shared = shared, prepare = prepare, file, generation = begin (State::loading)]
    {
        const auto isWanted = [&] { return shared->generation == generation && shared->device != nullptr; };

        {
            const std::scoped_lock hold (shared->mutex);
            if (! isWanted()) return;
        }

        // Reading a file and analyzing a loop take a while, so they happen without the lock.
        const auto sample = readSampleFile (file);
        const auto install = prepare (sample ? *sample : nullptr);

        const std::scoped_lock hold (shared->mutex);
        if (! isWanted()) return;

        install (*shared->device);
        shared->sample = sample ? *sample : nullptr;
        shared->error = sample ? std::string() : sample.error().message;
        shared->state = sample ? State::ready : State::failed;
        shared->finished.notify_all();
    });
}

SampleLoader::State SampleLoader::state() const     { const std::scoped_lock hold (shared->mutex); return shared->state; }
std::string SampleLoader::error() const             { const std::scoped_lock hold (shared->mutex); return shared->error; }
SamplePtr SampleLoader::current() const             { const std::scoped_lock hold (shared->mutex); return shared->sample; }

void SampleLoader::waitUntilLoaded() const
{
    std::unique_lock hold (shared->mutex);
    shared->finished.wait (hold, [&] { return shared->state != State::loading; });
}
}
