#include "Waveforms.h"

namespace daw::ui
{
std::shared_ptr<const Waveform> Waveform::read (const juce::File& file, const std::function<bool()>& shouldStop)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0) return {};

    auto result = std::make_shared<Waveform>();
    result->sampleRate = reader->sampleRate;
    result->duration = (double) reader->lengthInSamples / reader->sampleRate;
    result->levels[0].reserve ((std::size_t) (reader->lengthInSamples / finest + 1));

    const int numChannels = (int) reader->numChannels;
    constexpr int block = finest * 512;
    juce::AudioBuffer<float> audio (numChannels, block);

    for (juce::int64 at = 0; at < reader->lengthInSamples; at += block)
    {
        if (shouldStop && shouldStop()) return {};
        const int count = (int) std::min<juce::int64> (block, reader->lengthInSamples - at);
        if (! reader->read (audio.getArrayOfWritePointers(), numChannels, at, count)) return {};

        for (int i = 0; i < count; i += finest)
        {
            auto range = audio.findMinMax (0, i, std::min (finest, count - i));
            for (int c = 1; c < numChannels; ++c) range = range.getUnionWith (audio.findMinMax (c, i, std::min (finest, count - i)));
            const auto scaled = [] (float v) { return (juce::int8) juce::roundToInt (juce::jlimit (-1.0f, 1.0f, v) * 127.0f); };
            result->levels[0].push_back ({ scaled (range.getStart()), scaled (range.getEnd()) });
        }
    }

    for (std::size_t level = 1; level < numLevels; ++level)
    {
        const auto& finer = result->levels[level - 1];
        auto& peaks = result->levels[level];
        peaks.reserve (finer.size() / step + 1);

        for (std::size_t i = 0; i < finer.size(); ++i)
        {
            if (i % step == 0) { peaks.push_back (finer[i]); continue; }
            peaks.back().low = std::min (peaks.back().low, finer[i].low);
            peaks.back().high = std::max (peaks.back().high, finer[i].high);
        }
    }

    return result;
}

Waveform::Peak Waveform::between (double from, double to) const
{
    const double samples = (to - from) * sampleRate;
    std::size_t level = 0;
    double size = finest;
    while (level + 1 < numLevels && samples >= size * step) { ++level; size *= step; }

    const auto& peaks = levels[level];
    const auto last = (std::ptrdiff_t) peaks.size() - 1;
    if (last < 0 || to < 0 || from > duration) return {};
    const auto first = juce::jlimit<std::ptrdiff_t> (0, last, (std::ptrdiff_t) (from * sampleRate / size));
    const auto end = juce::jlimit<std::ptrdiff_t> (first, last, (std::ptrdiff_t) std::ceil (to * sampleRate / size) - 1);

    auto result = peaks[(std::size_t) first];
    for (auto i = first + 1; i <= end; ++i)
    {
        result.low = std::min (result.low, peaks[(std::size_t) i].low);
        result.high = std::max (result.high, peaks[(std::size_t) i].high);
    }

    return result;
}

//==============================================================================
struct Waveforms::Job final : juce::ThreadPoolJob
{
    Job (Waveforms& w, juce::String p) : ThreadPoolJob ("Waveform"), owner (w), path (std::move (p)) {}

    JobStatus runJob() override
    {
        auto waveform = Waveform::read (juce::File (path), [this] { return shouldExit(); });
        if (shouldExit()) return jobHasFinished;

        {
            const juce::ScopedLock hold (owner.lock);
            owner.finished.emplace_back (path, std::move (waveform));
        }

        owner.triggerAsyncUpdate();
        return jobHasFinished;
    }

    Waveforms& owner;
    juce::String path;
};

Waveforms::~Waveforms()
{
    pool.removeAllJobs (true, -1);
    cancelPendingUpdate();
}

Waveforms::Entry Waveforms::get (const juce::File& file)
{
    const auto& path = file.getFullPathName();
    auto found = files.find (path);

    if (found == files.end())
    {
        if (files.size() >= mostKept)
            files.erase (std::min_element (files.begin(), files.end(), [] (auto& a, auto& b) { return a.second.lastUsed < b.second.lastUsed; }));

        found = files.emplace (path, Kept()).first;
        pool.addJob (new Job (*this, path), true);
    }

    found->second.lastUsed = ++useCount;
    return found->second.entry;
}

void Waveforms::collect()
{
    std::vector<std::pair<juce::String, std::shared_ptr<const Waveform>>> done;

    {
        const juce::ScopedLock hold (lock);
        done.swap (finished);
    }

    for (auto& [path, waveform] : done)
        if (const auto found = files.find (path); found != files.end())
            found->second.entry = { waveform != nullptr ? State::ready : State::unreadable, waveform };
}

void Waveforms::handleAsyncUpdate()
{
    collect();
    if (onLoaded) onLoaded();
}

void Waveforms::waitUntilLoaded()
{
    while (pool.getNumJobs() > 0) juce::Thread::sleep (1);
    collect();
}
}
