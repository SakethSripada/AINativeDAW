#include "CollectFiles.h"

namespace daw::app
{
std::vector<juce::File> filesOutside (const Project& project, const juce::File& folder)
{
    std::vector<juce::File> files;
    for (auto& use : commands::filesUsed (project))
        if (! use.file.isAChildOf (folder) && use.file.existsAsFile() && std::find (files.begin(), files.end(), use.file) == files.end())
            files.push_back (use.file);

    return files;
}

Result<std::vector<Replacement>> copyFiles (const std::vector<juce::File>& files, const juce::File& destination)
{
    if (destination.createDirectory().failed()) return Error { "the folder " + destination.getFullPathName().toStdString() + " can't be written to" };
    std::vector<Replacement> copies;

    for (auto& file : files)
    {
        auto target = destination.getChildFile (file.getFileName());
        for (int n = 2; target.existsAsFile() && ! target.hasIdenticalContentTo (file); ++n)
            target = destination.getChildFile (file.getFileNameWithoutExtension() + " " + juce::String (n) + file.getFileExtension());

        if (! target.existsAsFile() && ! file.copyFileTo (target))
            return Error { "'" + file.getFileName().toStdString() + "' could not be copied; the disk may be full" };
        copies.push_back ({ file, target });
    }

    return copies;
}

std::vector<Replacement> findFiles (const std::vector<juce::File>& missing, const juce::File& folder, const std::function<bool()>& shouldStop)
{
    // How many folders have the same names, counted from the file upwards.
    const auto likeness = [] (juce::File a, juce::File b)
    {
        int count = 0;
        for (; a.getFileName() == b.getFileName() && ! a.isRoot() && ! b.isRoot(); a = a.getParentDirectory(), b = b.getParentDirectory()) ++count;
        return count;
    };

    std::vector<Replacement> found;

    for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFiles, juce::File::FollowSymlinks::noCycles))
    {
        if (shouldStop && shouldStop()) break;

        for (auto& file : missing)
        {
            const auto candidate = entry.getFile();
            if (candidate.getFileName() != file.getFileName()) continue;
            const auto known = std::find_if (found.begin(), found.end(), [&] (auto& r) { return r.from == file; });
            if (known == found.end())                                               found.push_back ({ file, candidate });
            else if (likeness (candidate, file) > likeness (known->to, file))       known->to = candidate;
        }
    }

    return found;
}
}
