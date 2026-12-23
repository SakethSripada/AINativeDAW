#include "ProjectFile.h"
#include "engine/EngineHost.h"

namespace daw
{
Status saveProject (const Project& project, const juce::File& file)
{
    project.edit().flushState();        // plugins write their state into the tree here
    const auto xml = project.edit().state.createXml();

    file.getParentDirectory().createDirectory();        // a new account may have no documents folder yet

    if (xml == nullptr || ! xml->writeTo (file))
        return Error { "couldn't write " + file.getFullPathName().toStdString() };

    return Ok {};
}

Result<std::unique_ptr<Project>> loadProject (te::Engine& engine, const juce::File& file)
{
    const auto name = file.getFileName().toStdString();
    if (! file.existsAsFile()) return Error { name + " doesn't exist" };

    auto state = juce::ValueTree::fromXml (file.loadFileAsString());
    if (! state.hasType (te::IDs::EDIT)) return Error { name + " is not a project" };

    auto project = openProject (engine, std::move (state));
    if (project == nullptr) return Error { name + " couldn't be opened" };
    return project;
}
}
