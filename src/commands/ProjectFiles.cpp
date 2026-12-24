#include "ProjectFiles.h"
#include "base/Text.h"
#include "model/ClipTakes.h"

namespace daw::commands
{
std::vector<FileUse> filesUsed (const Project& project)
{
    std::vector<FileUse> uses;

    for (auto& clip : clips::all (project))
    {
        if (clip.audio == nullptr) continue;
        const int playing = takes::choiceOf (project, clip).chosen;
        const auto files = takes::filesOf (*clip.audio);

        for (int take = 1; take <= (int) files.size(); ++take)
            uses.push_back ({ { Kind::clip, clip.number }, "file", files[(std::size_t) take - 1], take == playing ? 0 : take });
    }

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
        {
            if (r.from != use.file) continue;
            const auto to = quoteText (r.to.getFullPathName().toStdString());
            script += use.take > 0 ? "take.file(" + use.object.toString() + ", take=" + std::to_string (use.take) + ", file=" + to + ")\n"
                                   : use.object.toString() + "." + use.property + " = " + to + "\n";
        }

    return script;
}
}
