#include "ProjectFile.h"
#include "engine/Backups.h"
#include "engine/EngineHost.h"
#include "devices/DevicePlugin.h"
#include "sampled/InstrumentDevice.h"
#include "sampled/Packs.h"

namespace daw::projectfile
{
namespace
{
constexpr int formatVersion = 1;
const juce::Identifier version { "formatVersion" }, historyType { "HISTORY" };

/** Visits every place that names an audio file, with the property that does. */
template <class Visit>
void forEachPath (juce::ValueTree tree, Visit&& visit)
{
    if (tree.hasProperty (ids::sample)) visit (tree, ids::sample);
    if (tree.hasType (ids::deviceFiles)) for (int i = 0; i < tree.getNumProperties(); ++i) visit (tree, tree.getPropertyName (i));
    if (tree.hasType (te::IDs::AUDIOCLIP) || tree.hasType (ids::takeClip)) visit (tree, te::IDs::source);
    for (auto child : tree) forEachPath (child, visit);
}

juce::String quoted (const juce::File& file)        { return "'" + file.getFileName() + "'"; }
}

Snapshot capture (const Project& project)
{
    // Plugins write their settings into the state only when asked to.
    project.edit().flushState();
    return { project.edit().state.createCopy() };
}

Status write (const Snapshot& snapshot, const juce::File& file, Paths paths)
{
    auto state = snapshot.state.createCopy();     // paths differ from file to file
    state.getChildWithName (ids::project).setProperty (version, formatVersion, nullptr);
    state.removeChild (state.getChildWithName (te::IDs::INPUTDEVICES), nullptr);        // which tracks are ready to record isn't part of the song
    const auto folder = file.getParentDirectory();

    if (paths == Paths::relative)
        forEachPath (state, [&] (juce::ValueTree tree, const juce::Identifier& path)
        {
            const juce::File sample (tree[path].toString());
            if (sample.isAChildOf (folder)) tree.setProperty (path, sample.getRelativePathFrom (folder).replaceCharacter ('\\', '/'), nullptr);
        });

    if (const auto created = folder.createDirectory(); created.failed())
        return Error { "the folder could not be created: " + created.getErrorMessage().toStdString() };

    if (snapshot.history.isValid()) state.getOrCreateChildWithName (historyType, nullptr).copyPropertiesAndChildrenFrom (snapshot.history, nullptr);

    const juce::TemporaryFile temporary (file);
    const auto xml = state.createXml();

    if (xml == nullptr || ! xml->writeTo (temporary.getFile()) || ! temporary.overwriteTargetFileWithTemporary())
        return Error { quoted (file).toStdString() + " could not be written; the disk may be full or the folder read-only" };

    return Ok {};
}

Status save (const Project& project, const juce::File& file)        { return write (capture (project), file); }

Result<std::unique_ptr<Project>> open (te::Engine& engine, const juce::File& file, juce::ValueTree* history)
{
    const auto name = quoted (file).toStdString();
    if (! file.existsAsFile()) return Error { "there is no file " + file.getFullPathName().toStdString() };

    const auto xml = juce::parseXML (file);
    auto state = xml != nullptr ? juce::ValueTree::fromXml (*xml) : juce::ValueTree();
    const auto header = state.getChildWithName (ids::project);

    if (! state.hasType (te::IDs::EDIT) || ! header.isValid())  return Error { name + " is not a project, or is damaged" };
    if ((int) header[version] > formatVersion)                  return Error { name + " was made by a newer version of this application" };

    const auto log = state.getChildWithName (historyType);
    state.removeChild (log, nullptr);
    if (history != nullptr) *history = log;

    const auto folder = backups::isBackup (file) ? file.getParentDirectory().getParentDirectory() : file.getParentDirectory();

    forEachPath (state, [&] (juce::ValueTree tree, const juce::Identifier& path)
    {
        if (const auto text = tree[path].toString(); text.isNotEmpty() && ! juce::File::isAbsolutePath (text))
            tree.setProperty (path, folder.getChildFile (text).getFullPathName(), nullptr);
    });

    auto project = openProject (engine, state);
    if (project == nullptr) return Error { name + " could not be opened" };
    return project;
}

std::vector<juce::File> missingFiles (const Project& project)
{
    std::vector<juce::File> missing;

    forEachPath (project.edit().state, [&] (const juce::ValueTree& tree, const juce::Identifier& path)
    {
        const juce::File file (tree[path].toString());
        if (! file.existsAsFile() && std::find (missing.begin(), missing.end(), file) == missing.end()) missing.push_back (file);
    });

    return missing;
}

std::vector<std::string> missingSounds (const Project& project)
{
    using sampled::InstrumentDevice;
    std::vector<std::string> missing;

    for (auto* plugin : te::getAllPlugins (project.edit(), false))
    {
        const auto* device = dynamic_cast<const devices::DevicePlugin*> (plugin);
        if (device == nullptr || dynamic_cast<const InstrumentDevice*> (device->processor()) == nullptr) continue;

        // A file of its own takes the sound's place. The packs are asked rather than the device, which may still be loading.
        const auto name = device->dataText (InstrumentDevice::soundName);
        if (name.empty() || ! device->dataText (InstrumentDevice::soundFile).empty()) continue;
        if (const auto sound = sampled::findSound (name); ! sound && std::ranges::count (missing, sound.error().message) == 0) missing.push_back (sound.error().message);
    }

    return missing;
}
}
