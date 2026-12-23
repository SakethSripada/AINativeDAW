#include "SoundScan.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <unordered_map>

namespace daw::library
{
namespace
{
/** What only opening a file can tell. */
struct Header
{
    juce::int64 size = 0, modified = 0;
    double seconds = 0, tempo = 0;
};

using Headers = std::unordered_map<std::string, Header>;

constexpr const char* cacheVersion = "sounds 1";

/** A file of our own that can be lost at any time, so a line that makes no sense is left out. */
Headers readCache (const juce::File& file)
{
    Headers headers;
    juce::StringArray lines;
    file.readLines (lines);
    if (lines.isEmpty() || lines[0] != cacheVersion) return headers;
    headers.reserve ((std::size_t) lines.size());

    for (int i = 1; i < lines.size(); ++i)
    {
        const auto fields = juce::StringArray::fromTokens (lines[i], "\t", {});
        if (fields.size() == 5) headers[fields[4].toStdString()] = { fields[0].getLargeIntValue(), fields[1].getLargeIntValue(), fields[2].getDoubleValue(), fields[3].getDoubleValue() };
    }

    return headers;
}

void writeCache (const juce::File& file, const Headers& headers)
{
    juce::MemoryOutputStream text;
    text << cacheVersion << "\n";
    for (auto& [path, h] : headers)
        if (path.find_first_of ("\t\r\n") == std::string::npos)
            text << h.size << "\t" << h.modified << "\t" << h.seconds << "\t" << h.tempo << "\t" << juce::String::fromUTF8 (path.c_str()) << "\n";

    // Without a cache the next start is slower, and nothing else is lost.
    if (file.getParentDirectory().createDirectory().wasOk()) (void) file.replaceWithData (text.getData(), text.getDataSize());
}

double tempoFrom (const juce::AudioFormatReader& reader, double seconds)
{
    const auto& data = reader.metadataValues;
    if (data[juce::WavAudioFormat::acidOneShot] == "1" || seconds <= 0) return 0;
    const double beats = data[juce::WavAudioFormat::acidBeats].getDoubleValue();
    const double tempo = beats > 0 ? beats * 60.0 / seconds : 0;
    return tempo >= 40 && tempo <= 260 ? tempo : 0;
}

void useHeader (Sound& sound, const Header& header)
{
    sound.seconds = header.seconds;
    if (sound.facts.tempo || header.tempo <= 0) return;
    sound.facts.tempo = header.tempo;
    sound.facts.isLoop = true;
}

Sound describe (const juce::File& file, const juce::File& folder, int folderNumber, juce::int64 size, juce::int64 modified)
{
    Sound s;
    s.path = file.getFullPathName();
    s.name = file.getFileNameWithoutExtension();
    s.folder = folderNumber;
    s.size = size;
    s.modified = modified;

    const auto parent = file.getParentDirectory();
    auto folders = folder.getFileName();
    if (parent != folder) folders << "/" << parent.getRelativePathFrom (folder);
    s.facts = factsFrom (folders + "/" + s.name);
    s.text = (s.name + "\n" + folders + " " + juce::String (s.facts.type) + (s.facts.isLoop ? " loop" : "")).toLowerCase().toStdString();
    return s;
}
}

SoundIndexPtr scan (std::vector<juce::File> folders, const juce::File& cacheFile, const ScanControl& control)
{
    constexpr int progressEvery = 2000;                     // milliseconds
    constexpr const char* patterns = "*.wav;*.wave;*.aif;*.aiff;*.flac;*.ogg;*.mp3";
    const auto isStopped = [&] { return control.shouldStop && control.shouldStop(); };

    SoundIndex index;
    index.folders = std::move (folders);
    index.isComplete = false;
    auto known = readCache (cacheFile);
    std::vector<std::size_t> unknown;
    auto lastReport = juce::Time::getMillisecondCounter();

    const auto report = [&]
    {
        organise (index);
        if (control.onProgress) control.onProgress (std::make_shared<const SoundIndex> (index));
        lastReport = juce::Time::getMillisecondCounter();
    };

    for (std::size_t f = 0; f < index.folders.size(); ++f)
    {
        const auto& folder = index.folders[f];
        const auto first = index.sounds.size();

        for (const auto& entry : juce::RangedDirectoryIterator (folder, true, patterns, juce::File::findFiles | juce::File::ignoreHiddenFiles, juce::File::FollowSymlinks::noCycles))
        {
            if (isStopped()) return nullptr;

            // A folder inside another that was added would otherwise be listed twice.
            const bool isListed = std::any_of (index.folders.begin(), index.folders.end(), [&] (auto& other) { return other != folder && other.isAChildOf (folder) && entry.getFile().isAChildOf (other); });
            if (! isListed) index.sounds.push_back (describe (entry.getFile(), folder, (int) f, entry.getFileSize(), entry.getModificationTime().toMilliseconds()));
        }

        std::sort (index.sounds.begin() + (std::ptrdiff_t) first, index.sounds.end(), [] (auto& a, auto& b) { return a.path.compareNatural (b.path) < 0; });
    }

    Headers headers;
    headers.reserve (index.sounds.size());

    for (std::size_t i = 0; i < index.sounds.size(); ++i)
    {
        auto& sound = index.sounds[i];
        const auto old = known.find (sound.path.toStdString());

        if (old != known.end() && old->second.size == sound.size && old->second.modified == sound.modified)
        {
            useHeader (sound, old->second);
            headers.insert (*old);
        }
        else unknown.push_back (i);
    }

    if (! unknown.empty()) report();
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    for (auto i : unknown)
    {
        if (isStopped()) return nullptr;
        auto& sound = index.sounds[i];
        Header header { sound.size, sound.modified };

        if (const std::unique_ptr<juce::AudioFormatReader> reader { formats.createReaderFor (sound.file()) }; reader != nullptr && reader->sampleRate > 0)
        {
            header.seconds = (double) reader->lengthInSamples / reader->sampleRate;
            header.tempo = tempoFrom (*reader, header.seconds);
        }

        useHeader (sound, header);
        headers[sound.path.toStdString()] = header;
        if (juce::Time::getMillisecondCounter() - lastReport > progressEvery) report();
    }

    if (! unknown.empty() || headers.size() != known.size()) writeCache (cacheFile, headers);
    organise (index);
    index.isComplete = true;
    return std::make_shared<const SoundIndex> (std::move (index));
}
}
