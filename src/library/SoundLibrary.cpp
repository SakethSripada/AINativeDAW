#include "SoundLibrary.h"
#include "library/SoundScan.h"

namespace daw::library
{
SoundLibrary::SoundLibrary (juce::File c) : cache (std::move (c)) {}

SoundLibrary::~SoundLibrary()
{
    ++newest;                                       // makes the worker stop, so that this doesn't wait for a disk
    worker.removeAllJobs (true, -1);
    cancelPendingUpdate();
}

void SoundLibrary::setFolders (std::vector<Folder> folders)
{
    if (folders == added) return;
    const auto filesOf = [] (auto& list) { std::vector<juce::File> files; for (auto& f : list) files.push_back (f.file); return files; };
    const bool isSameFiles = filesOf (folders) == filesOf (added);
    added = std::move (folders);
    if (! isSameFiles) readAgain();
    listeners.call ([] (auto& l) { l.soundsChanged(); });
}

void SoundLibrary::readAgain()
{
    std::vector<juce::File> files;
    for (auto& f : added) files.push_back (f.file);

    worker.addJob ([this, files = std::move (files), reading = ++newest]
    {
        const ScanControl control { [&] { return newest != reading; }, [&] (SoundIndexPtr partial) { publish (reading, std::move (partial)); } };
        if (auto index = scan (files, cache, control)) publish (reading, std::move (index));
    });
}

void SoundLibrary::publish (int reading, SoundIndexPtr index)
{
    const juce::ScopedLock hold (lock);
    if (newest != reading) return;
    found = std::move (index);
    triggerAsyncUpdate();
}

void SoundLibrary::handleAsyncUpdate()
{
    {
        const juce::ScopedLock hold (lock);
        if (found == nullptr) return;
        current = std::exchange (found, nullptr);
    }

    listeners.call ([] (auto& l) { l.soundsChanged(); });
}

void SoundLibrary::waitUntilRead()
{
    while (worker.getNumJobs() > 0) juce::Thread::sleep (2);
    cancelPendingUpdate();
    handleAsyncUpdate();
}
}
