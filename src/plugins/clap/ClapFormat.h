#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace daw::plugins::clap
{
/** Finds and loads CLAP plugins. */
class ClapFormat final : public juce::AudioPluginFormat
{
public:
    static constexpr const char* name = "CLAP";

    juce::String getName() const override                                       { return name; }
    void findAllTypesForFile (juce::OwnedArray<juce::PluginDescription>&, const juce::String& file) override;
    bool fileMightContainThisPluginType (const juce::String& file) override     { return file.endsWithIgnoreCase (".clap") && juce::File::createFileWithoutCheckingPath (file).exists(); }
    juce::String getNameOfPluginFromIdentifier (const juce::String& file) override      { return juce::File::createFileWithoutCheckingPath (file).getFileNameWithoutExtension(); }
    bool pluginNeedsRescanning (const juce::PluginDescription& d) override      { return juce::File (d.fileOrIdentifier).getLastModificationTime() != d.lastFileModTime; }
    bool doesPluginStillExist (const juce::PluginDescription& d) override       { return juce::File::createFileWithoutCheckingPath (d.fileOrIdentifier).exists(); }
    bool canScanForPlugins() const override                                     { return true; }
    bool isTrivialToScan() const override                                       { return false; }
    juce::StringArray searchPathsForPlugins (const juce::FileSearchPath&, bool recursive, bool allowAsync) override;
    juce::FileSearchPath getDefaultLocationsToSearch() override;
    bool requiresUnblockedMessageThreadDuringCreation (const juce::PluginDescription&) const override     { return false; }

    /** After findAllTypesForFile() found nothing. */
    const juce::String& whyNothingWasFound() const                              { return lastError; }

private:
    juce::String lastError;

    void createPluginInstance (const juce::PluginDescription&, double sampleRate, int blockSize, PluginCreationCallback) override;
};
}
