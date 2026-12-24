#include "RecentSongs.h"
#include <condition_variable>
#include <mutex>
#include <set>

namespace daw::app
{
namespace
{
constexpr std::chrono::milliseconds patience { 50 };

/** The last folders that a file is in. */
juce::String lastFolders (const juce::File& file, int count)
{
    auto parts = juce::StringArray::fromTokens (file.getParentDirectory().getFullPathName(), juce::File::getSeparatorString(), {});
    parts.removeEmptyStrings();
    parts.removeRange (0, parts.size() - count);
    return parts.joinIntoString (juce::File::getSeparatorString());
}

/** As much of its folder as tells a song from the others with its name. */
juce::String folderAmong (const std::vector<RecentSongs::Song>& songs, const RecentSongs::Song& song)
{
    int count = 0;
    for (auto& other : songs)
        if (other.name == song.name && other.file != song.file)
            for (count = juce::jmax (1, count); count < 64 && lastFolders (other.file, count) == lastFolders (song.file, count);) ++count;
    return count > 0 ? lastFolders (song.file, count) : juce::String();
}
}

struct RecentSongs::Answers
{
    std::mutex mutex;
    std::condition_variable arrived;
    std::set<juce::String> asked;                       // and not answered yet
    std::map<juce::String, bool> found;
};

RecentSongs::RecentSongs() : answers (std::make_shared<Answers>())      { list.setMaxNumberOfItems (most); }

void RecentSongs::add (const juce::File& song)
{
    list.addFile (song);
    juce::RecentlyOpenedFilesList::registerRecentFileNatively (song);
    if (onChanged) onChanged (toText());
}

void RecentSongs::clear()
{
    list.clear();
    juce::RecentlyOpenedFilesList::clearRecentFilesNatively();
    if (onChanged) onChanged (toText());
}

std::vector<RecentSongs::Song> RecentSongs::songs()
{
    std::unique_lock lock (answers->mutex);
    std::vector<juce::String> asking;

    for (auto& path : list.getAllFilenames())
    {
        if (! answers->asked.insert (path).second) continue;        // still waiting since the last time
        answers->found.erase (path);
        asking.push_back (path);

        // A thread for each, so that a drive that doesn't answer holds up no other.
        juce::Thread::launch ([shared = answers, look = exists, path]
        {
            const bool isThere = look (juce::File (path));
            const std::scoped_lock answering (shared->mutex);
            shared->found[path] = isThere;
            shared->asked.erase (path);
            shared->arrived.notify_all();
        });
    }

    answers->arrived.wait_for (lock, patience, [&] { return std::ranges::none_of (asking, [&] (auto& path) { return answers->asked.contains (path); }); });

    std::vector<Song> all;
    for (auto& path : list.getAllFilenames())
    {
        const auto answer = answers->found.find (path);
        const bool isAnswered = answer != answers->found.end();
        if (const juce::File file (path); ! isAnswered || answer->second) all.push_back ({ file, file.getFileNameWithoutExtension(), {}, isAnswered });
    }

    for (auto& song : all) song.folder = folderAmong (all, song);
    return all;
}

juce::PopupMenu RecentSongs::menu (std::function<void (juce::File)> open)
{
    juce::PopupMenu rows;

    for (auto& song : songs())
    {
        juce::PopupMenu::Item row (song.name);
        row.shortcutKeyDescription = song.isReachable ? song.folder : juce::String ("Its drive doesn't answer");
        row.isEnabled = song.isReachable;
        row.action = [open, file = song.file] { open (file); };
        rows.addItem (std::move (row));
    }

    if (rows.getNumItems() == 0) return rows;
    rows.addSeparator();
    rows.addItem ("Clear list", [this] { clear(); });
    return rows;
}
}
