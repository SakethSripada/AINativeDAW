#include "ProjectFiles.h"
#include "base/Text.h"
#include "model/AudioClips.h"

namespace daw::commands
{
std::vector<FileUse> filesUsed (const Project& project)
{
    std::vector<FileUse> uses;
    for (auto* clip : audioclips::all (project))
        uses.push_back ({ { Kind::clip, Project::numberOf (clip->state) }, "file", audioclips::fileOf (*clip) });

    std::vector<Ref> places { { Kind::master, 0 } };
    for (auto* track : project.tracks()) places.push_back ({ Kind::track, Project::numberOf (track->state) });

    for (auto place : places)
        for (auto* device : project.devicesOn (place))
        {
            const Ref ref { Kind::device, Project::numberOf (device->state) };
            const auto files = device->state.getChildWithName (ids::deviceFiles);

            for (int i = 0; i < files.getNumProperties(); ++i)
                if (const auto name = files.getPropertyName (i); juce::File::isAbsolutePath (files[name].toString()))
                    uses.push_back ({ ref, name.toString().toStdString(), juce::File (files[name].toString()) });

            if (const auto path = device->state[ids::sample].toString(); juce::File::isAbsolutePath (path))
                uses.push_back ({ ref, "sample", juce::File (path) });
        }

    return uses;
}

std::string scriptToReplace (const Project& project, const std::vector<Replacement>& replacements)
{
    std::string script;
    for (auto& use : filesUsed (project))
        for (auto& r : replacements)
            if (r.from == use.file) script += use.object.toString() + "." + use.property + " = " + quoteText (r.to.getFullPathName().toStdString()) + "\n";

    return script;
}
}
