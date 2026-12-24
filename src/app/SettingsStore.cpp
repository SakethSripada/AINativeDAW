#include "SettingsStore.h"
#include "Autosave.h"

namespace daw::app
{
namespace
{
constexpr const char* autosaveKey = "autosaveSeconds";
constexpr const char* connectKey = "agentsMayConnect";
constexpr const char* applyKey = "agentsMayApply";
constexpr const char* sampleFoldersKey = "agentSampleFolders";
constexpr const char* exportFoldersKey = "agentExportFolders";
constexpr const char* staysKey = "staysWhereStopped";
constexpr const char* motionKey = "motion";
constexpr const char* motionNames[] { "system", "full", "reduced" };      // in the order of the setting

/** A path each line. */
std::vector<juce::File> foldersIn (const juce::String& text)
{
    std::vector<juce::File> folders;
    for (auto& path : juce::StringArray::fromLines (text))
        if (juce::File::isAbsolutePath (path)) folders.push_back (juce::File (path));
    return folders;
}

juce::String textFor (const std::vector<juce::File>& folders)
{
    juce::StringArray paths;
    for (auto& f : folders) paths.add (f.getFullPathName());
    return paths.joinIntoString ("\n");
}
}

ui::Settings loadSettings (const juce::PropertiesFile& file)
{
    const ui::Settings usual;
    return { file.getIntValue (autosaveKey, Autosave::usualInterval),
             file.getBoolValue (connectKey, usual.agentsMayConnect),
             file.getBoolValue (applyKey, usual.agentsMayApply),
             foldersIn (file.getValue (sampleFoldersKey)),
             foldersIn (file.getValue (exportFoldersKey)),
             file.getBoolValue (staysKey, usual.staysWhereStopped),
             (ui::motion::Setting) juce::jmax (0, juce::StringArray (motionNames, 3).indexOf (file.getValue (motionKey))) };
}

void saveSettings (juce::PropertiesFile& file, const ui::Settings& settings)
{
    file.setValue (autosaveKey, settings.autosaveSeconds);
    file.setValue (connectKey, settings.agentsMayConnect);
    file.setValue (applyKey, settings.agentsMayApply);
    file.setValue (sampleFoldersKey, textFor (settings.sampleFolders));
    file.setValue (exportFoldersKey, textFor (settings.exportFolders));
    file.setValue (staysKey, settings.staysWhereStopped);
    file.setValue (motionKey, motionNames[(int) settings.motion]);
    file.saveIfNeeded();
}
}
