#include "Recovery.h"

namespace daw
{
namespace
{
constexpr int maxPrograms = 32;

/** The project's name and file are written next to the copy, so that listing copies doesn't
    mean reading whole projects. */
juce::File detailsOf (const juce::File& copy)       { return copy.withFileExtension (".json"); }
}

Recovery::Recovery (juce::File folder, FileWorker& w) : root (std::move (folder)), worker (w)
{
    for (int i = 1; i <= maxPrograms && ownLock == nullptr; ++i)
    {
        ownFolder = root.getChildFile (juce::String (i));
        ownLock = tryLock (ownFolder);
    }

    // With the folder unlocked the copies are still made, but a second program may offer them too.
    for (auto& copy : leftBehind())
        if (juce::Time::getCurrentTime() - copy.time > juce::RelativeTime::days (daysKept)) remove (copy);
}

std::unique_ptr<juce::InterProcessLock> Recovery::tryLock (const juce::File& folder) const
{
    auto lock = std::make_unique<juce::InterProcessLock> ("AINativeDAW-" + juce::String::toHexString (folder.getFullPathName().hashCode64()));
    return lock->enter (0) ? std::move (lock) : nullptr;
}

std::vector<Recovery::Copy> Recovery::copiesIn (const juce::File& folder) const
{
    std::vector<Copy> copies;

    for (auto& file : folder.findChildFiles (juce::File::findFiles, false, juce::String ("*") + projectfile::extension))
    {
        const auto details = juce::JSON::parse (detailsOf (file));
        const auto name = details["name"].toString(), original = details["original"].toString();
        copies.push_back ({ file, name.isNotEmpty() ? name : juce::String ("Untitled"),
                            juce::File::isAbsolutePath (original) ? juce::File (original) : juce::File(), file.getLastModificationTime() });
    }

    return copies;
}

std::vector<Recovery::Copy> Recovery::leftBehind() const
{
    std::vector<Copy> copies;

    for (auto& folder : root.findChildFiles (juce::File::findDirectories, false))
    {
        // A lock that this program holds would be granted to it again, so its own folder is told apart by name.
        const bool isOwn = folder == ownFolder;
        const auto lock = isOwn ? nullptr : tryLock (folder);
        if (! isOwn && lock == nullptr) continue;

        for (auto& copy : copiesIn (folder))
            if (removed.count (copy.file) == 0 && (! isOwn || inUse.count (copy.file.getFileName()) == 0)) copies.push_back (copy);
    }

    std::sort (copies.begin(), copies.end(), [] (auto& a, auto& b) { return a.time > b.time; });
    return copies;
}

Recovery::Copy Recovery::newCopy() const
{
    Copy copy;
    copy.file = ownFolder.getChildFile (juce::Uuid().toString() + projectfile::extension);
    inUse.insert (copy.file.getFileName());
    return copy;
}

Result<Recovery::Copy> Recovery::take (const Copy& copy)
{
    auto own = copy;
    own.file = ownFolder.getChildFile (copy.file.getFileName());

    if (own.file != copy.file)
    {
        if (ownFolder.createDirectory().failed() || ! copy.file.moveFileTo (own.file))
            return Error { copy.file.existsAsFile() ? "the recovered copy could not be moved to " + ownFolder.getFullPathName().toStdString()
                                                    : std::string ("another copy of the application has recovered this project already") };
        detailsOf (copy.file).moveFileTo (detailsOf (own.file));
    }

    inUse.insert (own.file.getFileName());
    return own;
}

void Recovery::write (const Copy& copy, projectfile::Snapshot snapshot, std::function<void (Status)> done)
{
    worker.run ([copy, snapshot = std::move (snapshot)]() -> Status
    {
        if (copy.file.getParentDirectory().createDirectory().failed())
            return Error { "the folder " + copy.file.getParentDirectory().getFullPathName().toStdString() + " could not be created" };

        juce::DynamicObject::Ptr details (new juce::DynamicObject());
        details->setProperty ("name", copy.name);
        details->setProperty ("original", copy.original.getFullPathName());
        if (! detailsOf (copy.file).replaceWithText (juce::JSON::toString (details.get())))
            return Error { detailsOf (copy.file).getFullPathName().toStdString() + " could not be written; the disk may be full" };

        return projectfile::write (snapshot, copy.file, projectfile::Paths::absolute);
    }, std::move (done));
}

void Recovery::remove (const Copy& copy)
{
    removed.insert (copy.file);
    worker.run ([copy]() -> Status
    {
        copy.file.deleteFile();
        detailsOf (copy.file).deleteFile();
        return Ok {};
    });
}
}
