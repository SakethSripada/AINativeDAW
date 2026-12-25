#pragma once

#include "library/SoundSearch.h"
#include <atomic>
#include <juce_events/juce_events.h>

namespace daw::library
{
/** The folders of sounds that the user added, and what is in them. Folders are read in the
    background. Message thread only. */
class SoundLibrary : private juce::AsyncUpdater
{
public:
    struct Folder
    {
        juce::File file;
        bool mayAgentsUse = false;
        juce::String pack {};                       // the name of the sound pack that brought it, if the user didn't add it
        bool operator== (const Folder&) const = default;
    };

    struct Listener
    {
        virtual ~Listener() = default;
        virtual void soundsChanged() = 0;           // the folders, or what was found in them
    };

    /** The folders of samples in the sound packs that are installed. Everyone may use them. */
    static std::vector<Folder> foldersOfPacks();

    /** The cache is a file of its own that makes the next start quick. */
    explicit SoundLibrary (juce::File cache);
    ~SoundLibrary() override;

    void addListener (Listener* l)                  { listeners.add (l); }
    void removeListener (Listener* l)               { listeners.remove (l); }

    const std::vector<Folder>& folders() const      { return added; }
    void setFolders (std::vector<Folder>);

    /** Looks for files that came or went. */
    void readAgain();

    /** What is known now. Never null. */
    SoundIndexPtr index() const                     { return current; }

    void waitUntilRead();                           // for tests and programs without a window

private:
    const juce::File cache;
    std::vector<Folder> added;
    SoundIndexPtr current = std::make_shared<const SoundIndex>();
    juce::ListenerList<Listener> listeners;
    std::atomic<int> newest { 0 };                  // counts readings, so that an older one stops
    juce::CriticalSection lock;                     // of found only
    SoundIndexPtr found;
    juce::ThreadPool worker { juce::ThreadPoolOptions().withNumberOfThreads (1).withThreadName ("Sound library").withDesiredThreadPriority (juce::Thread::Priority::low) };

    void publish (int reading, SoundIndexPtr);
    void handleAsyncUpdate() override;
};
}
