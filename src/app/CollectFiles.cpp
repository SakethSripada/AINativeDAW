#include "CollectFiles.h"
#include "base/Text.h"
#include "model/AudioClips.h"

namespace daw::app
{
namespace
{
/** Calls visit with each object that uses a file, the name of its property, and the file. */
template <class Visit>
void forEachUse (const Project& project, Visit&& visit)
{
    for (auto* clip : audioclips::all (project))
        visit (Ref { Kind::clip, Project::numberOf (clip->state) }, "file", audioclips::fileOf (*clip));

    std::vector<Ref> places { { Kind::master, 0 } };
    for (auto* track : project.tracks()) places.push_back ({ Kind::track, Project::numberOf (track->state) });

    for (auto place : places)
        for (auto* device : project.devicesOn (place))
            if (const auto path = device->state[ids::sample].toString(); juce::File::isAbsolutePath (path))
                visit (Ref { Kind::device, Project::numberOf (device->state) }, "sample", juce::File (path));
}
}

std::vector<juce::File> filesOutside (const Project& project, const juce::File& folder)
{
    std::vector<juce::File> files;
    forEachUse (project, [&] (Ref, const char*, const juce::File& file)
    {
        if (! file.isAChildOf (folder) && file.existsAsFile() && std::find (files.begin(), files.end(), file) == files.end()) files.push_back (file);
    });

    return files;
}

Result<std::vector<CopiedFile>> copyFiles (const std::vector<juce::File>& files, const juce::File& destination)
{
    if (destination.createDirectory().failed()) return Error { "the folder " + destination.getFullPathName().toStdString() + " can't be written to" };
    std::vector<CopiedFile> copies;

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

std::string scriptToUse (const Project& project, const std::vector<CopiedFile>& copies)
{
    std::string script;
    forEachUse (project, [&] (Ref object, const char* property, const juce::File& file)
    {
        for (auto& copy : copies)
            if (copy.from == file) script += object.toString() + "." + property + " = " + quoteText (copy.to.getFullPathName().toStdString()) + "\n";
    });

    return script;
}
}
