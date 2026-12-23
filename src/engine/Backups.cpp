#include "Backups.h"
#include <algorithm>
#include <set>

namespace daw::backups
{
namespace
{
constexpr const char* folderName = "Backups";
constexpr const char* timeFormat = "%Y-%m-%d %H-%M-%S";
constexpr int timeLength = 19;

juce::String nameOf (const juce::File& backup)      { return backup.getFileNameWithoutExtension().dropLastCharacters (timeLength + 1); }
}

std::optional<juce::Time> timeOf (const juce::File& file)
{
    const auto name = file.getFileNameWithoutExtension();
    const auto time = name.getLastCharacters (timeLength);

    if (file.getParentDirectory().getFileName() != folderName || name.length() < timeLength + 2 || name[name.length() - timeLength - 1] != ' ')
        return {};

    const auto part = [&] (int start, int length) { return time.substring (start, start + length).getIntValue(); };
    const juce::Time parsed (part (0, 4), part (5, 2) - 1, part (8, 2), part (11, 2), part (14, 2), part (17, 2));
    if (parsed.formatted (timeFormat) != time) return {};
    return parsed;
}

bool isBackup (const juce::File& file)              { return timeOf (file).has_value(); }

juce::File projectOf (const juce::File& backup)
{
    return backup.getParentDirectory().getSiblingFile (nameOf (backup) + backup.getFileExtension());
}

std::vector<juce::File> of (const juce::File& project)
{
    std::vector<juce::File> found;

    for (auto& file : project.getSiblingFile (folderName).findChildFiles (juce::File::findFiles, false, "*" + project.getFileExtension()))
        if (isBackup (file) && projectOf (file) == project)
            found.push_back (file);

    std::sort (found.begin(), found.end(), [] (auto& a, auto& b) { return *timeOf (a) > *timeOf (b); });
    return found;
}

std::vector<bool> worthKeeping (const std::vector<juce::Time>& times)
{
    constexpr std::size_t latest = 5, days = 5;
    std::vector<bool> keep;
    std::set<juce::String> daysSeen;

    for (std::size_t i = 0; i < times.size(); ++i)
    {
        const auto day = times[i].formatted ("%Y-%m-%d");

        if (i < latest)
        {
            daysSeen.insert (day);
            keep.push_back (true);
        }
        else
        {
            keep.push_back ((std::size_t) std::count (keep.begin(), keep.end(), true) < latest + days
                              && daysSeen.insert (day).second);
        }
    }

    return keep;
}

Status keep (const juce::File& project)
{
    if (! project.existsAsFile()) return Ok {};

    const auto folder = project.getSiblingFile (folderName);
    const auto backup = folder.getChildFile (project.getFileNameWithoutExtension() + " " + project.getLastModificationTime().formatted (timeFormat) + project.getFileExtension());

    if (folder.createDirectory().failed() || ! project.copyFileTo (backup))
        return Error { "no backup of the version before could be kept in " + folder.getFullPathName().toStdString() };

    const auto all = of (project);
    std::vector<juce::Time> times;
    for (auto& file : all) times.push_back (*timeOf (file));
    const auto isKept = worthKeeping (times);
    for (std::size_t i = 0; i < all.size(); ++i)
        if (! isKept[i]) all[i].deleteFile();

    return Ok {};
}
}
