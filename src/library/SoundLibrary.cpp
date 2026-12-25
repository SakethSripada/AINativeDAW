#include "SoundLibrary.h"
#include "library/SoundScan.h"
#include "sampled/PackFile.h"
#include "sampled/Packs.h"

namespace daw::library
{
SoundLibrary::SoundLibrary (juce::File c) : cache (std::move (c)) {}

SoundLibrary::~SoundLibrary()
{
    ++newest;                                       // makes the worker stop, so that this doesn't wait for a disk
    worker.removeAllJobs (true, -1);
    cancelPendingUpdate();
}

std::vector<SoundLibrary::Folder> SoundLibrary::foldersOfPacks()
{
    std::vector<Folder> folders;
    for (auto& pack : sampled::installedPacks())
    {
        const auto folder = sampled::toFile (pack.folder);
        const bool hasSamples = folder.getChildFile ("Loops").isDirectory() || folder.getChildFile ("One-shots").isDirectory();
        if (hasSamples) folders.push_back ({ folder, true, juce::String::fromUTF8 (pack.name.c_str()) });
    }
    return folders;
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
