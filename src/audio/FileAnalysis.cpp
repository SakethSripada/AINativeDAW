#include "FileAnalysis.h"
#include "dsp/analysis/BeatTracker.h"
#include "dsp/analysis/KeyDetector.h"
#include "dsp/analysis/MaterialDetector.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <list>
#include <mutex>

namespace daw::audio
{
namespace
{
constexpr double longestMinutes = 20;
constexpr std::size_t mostRemembered = 64;

struct Memory
{
    struct Entry { juce::String path; juce::int64 changed = 0; std::shared_ptr<const FileAnalysis> analysis; juce::String problem; };

    std::mutex mutex;
    std::list<Entry> entries;                           // the newest first
    std::mutex working;                                 // one at a time, as two would mostly be at the same file
};

Memory& memory()
{
    static Memory shared;
    return shared;
}

/** Null if nobody has been at the file, or at this version of it. Hold the mutex. */
const Memory::Entry* remembered (const juce::File& file)
{
    auto& entries = memory().entries;
    const auto found = std::find_if (entries.begin(), entries.end(), [&, changed = file.getLastModificationTime().toMilliseconds()] (auto& e) { return e.path == file.getFullPathName() && e.changed == changed; });
    if (found == entries.end()) return nullptr;
    entries.splice (entries.begin(), entries, found);
    return &entries.front();
}

void remember (const juce::File& file, juce::int64 changed, std::shared_ptr<const FileAnalysis> analysis, juce::String problem)
{
    const std::scoped_lock hold (memory().mutex);
    auto& entries = memory().entries;
    entries.push_front ({ file.getFullPathName(), changed, std::move (analysis), std::move (problem) });
    if (entries.size() > mostRemembered) entries.pop_back();
}

/** What the name says counts for more than what is heard. */
std::optional<dsp::Material> materialNamed (const juce::String& name)
{
    auto words = juce::StringArray::fromTokens (name.toLowerCase(), " _-.()[]", {});
    words.removeEmptyStrings();
    for (int i = words.size() - 2; --i >= 0;)                   // the style, whatever plays
        if (words[i] == "drum" && (words[i + 1] == "and" || words[i + 1] == "n" || words[i + 1] == "&") && words[i + 2] == "bass") words.removeRange (i, 3);

    const auto has = [&] (std::initializer_list<const char*> list) { return std::ranges::any_of (list, [&] (auto* word) { return words.contains (word); }); };
    if (has ({ "vocal", "vocals", "vox", "voice", "acapella", "acappella", "acapellas", "rap", "singer" }))  return dsp::Material::voice;
    if (has ({ "drum", "drums", "break", "breakbeat", "drumloop", "percussion", "perc", "hats", "hihat" }))   return dsp::Material::drums;
    return {};
}

/** Both channels together, which is all that finding beats and a key needs. */
Result<std::shared_ptr<const dsp::SampleBuffer>> readMono (const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    const auto name = "'" + file.getFileName().toStdString() + "'";
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0) return Error { name + " is missing or can't be read as audio" };
    if ((double) reader->lengthInSamples > reader->sampleRate * 60.0 * longestMinutes) return Error { name + " is longer than " + std::to_string ((int) longestMinutes) + " minutes, too long to look for its beats" };

    juce::AudioBuffer<float> audio (juce::jlimit (1, 2, (int) reader->numChannels), (int) reader->lengthInSamples);
    if (! reader->read (&audio, 0, audio.getNumSamples(), 0, true, true)) return Error { name + " could not be read to the end" };
    if (audio.getNumChannels() > 1) audio.addFrom (0, 0, audio, 1, 0, audio.getNumSamples());
    return dsp::SampleBuffer::create ({ audio.getReadPointer (0), (std::size_t) audio.getNumSamples() }, {}, reader->sampleRate);
}

/** Ends with JUCE, before what its jobs use. */
struct Worker final : juce::DeletedAtShutdown
{
    ~Worker() override      { clearSingletonInstance(); }
    JUCE_DECLARE_SINGLETON_INLINE (Worker, false)

    juce::ThreadPool pool { juce::ThreadPoolOptions().withNumberOfThreads (1).withThreadName ("Audio analysis").withDesiredThreadPriority (juce::Thread::Priority::low) };
};
}

std::vector<FileBeats::Marker> FileAnalysis::markers (double level) const
{
    std::vector<FileBeats::Marker> result;
    if (beats.size() < 2) return result;
    const auto numberOf = [&] (std::size_t i) { return ((double) i - firstDownbeat) * level + 1.0; };

    if (isSteady)
    {
        const auto last = beats.size() - 1, first = std::min ((std::size_t) firstDownbeat, last - 1);
        return { { beats[first], numberOf (first) }, { beats[last], numberOf (last) } };
    }

    for (auto i = (std::size_t) (firstDownbeat % beatsPerBar); i < beats.size(); i += (std::size_t) beatsPerBar) result.push_back ({ beats[i], numberOf (i) });
    if (result.empty() || result.back().seconds < beats.back()) result.push_back ({ beats.back(), numberOf (beats.size() - 1) });
    return result;
}

Result<std::shared_ptr<const FileAnalysis>> analyze (const juce::File& file)
{
    if (auto known = knownAnalysis (file)) return known;
    const std::scoped_lock hold (memory().working);
    if (auto known = knownAnalysis (file)) return known;    // someone else was at it

    const auto changed = file.getLastModificationTime().toMilliseconds();
    const auto buffer = readMono (file);
    if (! buffer) { remember (file, changed, nullptr, juce::String::fromUTF8 (buffer.error().message.c_str())); return buffer.error(); }

    auto result = std::make_shared<FileAnalysis>();
    result->seconds = (double) (*buffer)->numFrames() / (*buffer)->sampleRate();
    const auto rhythm = dsp::analyzeRhythm (**buffer);
    auto found = dsp::trackBeats (**buffer, rhythm);

    constexpr float sensitivity = 50;
    for (auto& onset : rhythm.onsets)
        if (onset.strength >= dsp::minimumStrength (sensitivity)) result->attacks.push_back ((double) onset.frame / rhythm.sampleRate);

    // Sounds without a beat have onsets as well, but they don't agree on one.
    if (found.beatsPerMinute > 0 && found.confidence > 0.35f)
    {
        result->tempo = found.beatsPerMinute;
        result->isSteady = found.isSteady;
        result->beats = std::move (found.beats);
        result->firstDownbeat = found.firstDownbeat;
        result->beatsPerBar = found.beatsPerBar;
    }

    if (const auto key = dsp::detectKey (**buffer); key && key->confidence > 0.05f)
    {
        result->key = MusicalKey { key->root, key->isMinor };
        // Instruments and voices are this far off anyway, so correcting less would rather put a sound out of tune.
        constexpr double least = 10;
        result->tuning = std::abs (key->tuning) < least ? 0.0 : key->tuning;
    }

    const auto named = materialNamed (file.getFileNameWithoutExtension());
    result->material = named ? *named : dsp::detectMaterial (**buffer, result->key.has_value()).material;

    remember (file, changed, result, {});
    return std::shared_ptr<const FileAnalysis> (std::move (result));
}

std::shared_ptr<const FileAnalysis> knownAnalysis (const juce::File& file)
{
    const std::scoped_lock hold (memory().mutex);
    const auto* known = remembered (file);
    return known != nullptr ? known->analysis : nullptr;
}

juce::String knownProblem (const juce::File& file)
{
    const std::scoped_lock hold (memory().mutex);
    const auto* known = remembered (file);
    return known != nullptr ? known->problem : juce::String();
}

bool isAnalyzed (const juce::File& file)     { return knownAnalysis (file) != nullptr; }

void analyzeSoon (const juce::File& file)
{
    if (knownAnalysis (file) != nullptr) return;
    Worker::getInstance()->pool.addJob ([file] { (void) analyze (file); });
}
}
