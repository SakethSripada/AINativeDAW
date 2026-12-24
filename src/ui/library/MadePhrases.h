#pragma once

#include "commands/PresetAudition.h"
#include <condition_variable>
#include <deque>
#include <juce_audio_formats/juce_audio_formats.h>
#include <list>
#include <mutex>

namespace daw::ui
{
/** The phrases that sounds are heard with, made before anybody clicks. The latest stay in memory, and more of them in a
    folder for the next time. A phrase in another key or tempo is another one. */
class MadePhrases
{
public:
    using Audio = std::shared_ptr<const commands::StereoAudio>;
    struct Wanted { std::string id; presets::Preset preset; commands::PhraseFit fit; };

    /** Without a folder they are only kept in memory. */
    explicit MadePhrases (juce::File folder = {});
    ~MadePhrases();

    /** At once, or nothing if it isn't in memory. */
    Audio find (const Wanted&) const;

    /** The same with those in the folder. Any thread, as it reads a file. */
    Audio load (const Wanted&);

    /** Makes these in the background, the first one first, in place of any that were asked for before. */
    void makeSoon (std::vector<Wanted>);

    /** For whoever played one that wasn't there yet. Any thread. */
    void keep (const Wanted&, commands::StereoAudio);

    /** From the folder, or made now. Any thread. */
    Audio make (const Wanted&, const std::function<bool()>& shouldStop = {});

    void finish();                                      // for tests

private:
    static constexpr std::size_t mostInMemory = 40;
    static constexpr juce::int64 mostOnDisk = 150'000'000;

    const juce::File folder;
    mutable std::mutex mutex;
    mutable std::list<std::pair<std::string, Audio>> kept;      // the last one used first
    std::deque<Wanted> queue;
    std::condition_variable woken;
    bool isClosing = false, isBusy = false;
    int round = 0;                                              // goes up with every new queue
    std::thread worker;

    void run();
    void remember (const std::string& key, Audio);
    juce::File fileFor (const std::string& key) const;
    Audio read (const juce::File&) const;
    void write (const juce::File&, const commands::StereoAudio&) const;
    void tidyFolder() const;
};
}
