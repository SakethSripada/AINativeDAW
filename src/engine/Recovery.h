#pragma once

#include "engine/FileWorker.h"
#include "engine/ProjectFile.h"
#include <set>

namespace daw
{
/** Copies of unsaved work, kept away from the user's own files. A copy is deleted when its
    project is saved or closed, so one that is still there belongs to a program that crashed.

    Each running program writes to a folder that it has locked. The system releases the lock
    however the program ends, which tells copies left behind from those in use elsewhere.

    Message thread only. Files are written on the worker. */
class Recovery
{
public:
    /** The folder is shared by every copy of the application that runs. */
    Recovery (juce::File folder, FileWorker&);

    struct Copy
    {
        juce::File file;                // the copy itself
        juce::String name;              // of the project
        juce::File original;            // where the project was saved last, if it was
        juce::Time time;                // when the copy was made

        bool operator== (const Copy&) const = default;
    };

    /** What crashed programs left, newest first. */
    std::vector<Copy> leftBehind() const;

    /** Makes a copy this program's own, so that no other offers it. It stays on disk until it is
        removed. Fails if another program was quicker. */
    Result<Copy> take (const Copy&);

    /** A place for a project that has no copy yet. */
    Copy newCopy() const;

    /** Replaces what the copy holds, or makes it. */
    void write (const Copy&, projectfile::Snapshot, std::function<void (Status)> done);
    void remove (const Copy&);

    static constexpr int daysKept = 30;             // copies that the user was offered but never opened

private:
    const juce::File root;
    juce::File ownFolder;
    std::unique_ptr<juce::InterProcessLock> ownLock;
    mutable std::set<juce::String> inUse;           // files in our own folder that aren't left behind
    std::set<juce::File> removed;                   // or about to be
    FileWorker& worker;

    std::unique_ptr<juce::InterProcessLock> tryLock (const juce::File& folder) const;
    std::vector<Copy> copiesIn (const juce::File& folder) const;
};
}
