#include "ClapFormat.h"
#include "ClapInstance.h"
#include <set>

namespace daw::plugins::clap
{
namespace
{
juce::String textOf (const char* text)      { return text != nullptr ? juce::String (juce::CharPointer_UTF8 (text)) : juce::String(); }

juce::PluginDescription describe (const clap_plugin_descriptor& d, const juce::File& file)
{
    juce::StringArray features;
    for (auto* f = d.features; f != nullptr && *f != nullptr; ++f) features.add (textOf (*f));

    juce::PluginDescription result;
    result.name = textOf (d.name);
    result.descriptiveName = textOf (d.description);
    result.pluginFormatName = ClapFormat::name;
    result.category = features.joinIntoString ("|");
    result.manufacturerName = textOf (d.vendor);
    result.version = textOf (d.version);
    result.fileOrIdentifier = file.getFullPathName();
    result.lastFileModTime = file.getLastModificationTime();
    result.uniqueId = result.deprecatedUid = textOf (d.id).hashCode();
    result.isInstrument = features.contains (CLAP_PLUGIN_FEATURE_INSTRUMENT);
    return result;
}
}

void ClapFormat::findAllTypesForFile (juce::OwnedArray<juce::PluginDescription>& found, const juce::String& path)
{
    if (! fileMightContainThisPluginType (path)) return;
    const juce::File file (path);
    auto& error = lastError = {};
    const auto library = ClapLibrary::open (file, error);
    if (library == nullptr) return;

    for (auto* d : library->descriptors())
    {
        auto description = describe (*d, file);

        // Making each one shows here, and not in a song, that one crashes. It also tells how many channels there are.
        if (auto host = ClapHost::create (library, *d, error))
        {
            const ClapInstance instance (std::move (host), description);
            description.numInputChannels = instance.getTotalNumInputChannels();
            description.numOutputChannels = instance.getTotalNumOutputChannels();
        }
        else continue;

        found.add (std::make_unique<juce::PluginDescription> (description));
    }
}

juce::StringArray ClapFormat::searchPathsForPlugins (const juce::FileSearchPath& folders, bool recursive, bool)
{
    juce::StringArray files;
    std::set<juce::String> visited;                 // or a link to a folder further up would lead round in circles

    const std::function<void (const juce::File&)> look = [&] (const juce::File& place)
    {
        const auto folder = place.isSymbolicLink() ? place.getLinkedTarget() : place;
        if (! visited.insert (folder.getFullPathName()).second) return;

        for (const auto& entry : juce::RangedDirectoryIterator (folder, false, "*", juce::File::findFilesAndDirectories))
        {
            const auto file = entry.getFile();
            if (file.hasFileExtension ("clap"))                files.add (file.getFullPathName());
            else if (recursive && file.isDirectory())          look (file);
        }
    };

    for (int i = 0; i < folders.getNumPaths(); ++i) look (folders[i]);
    return files;
}

juce::FileSearchPath ClapFormat::getDefaultLocationsToSearch()
{
    const auto extra = juce::SystemStats::getEnvironmentVariable ("CLAP_PATH", {});

   #if JUCE_WINDOWS
    juce::FileSearchPath folders (extra);
    folders.add (juce::File::getSpecialLocation (juce::File::windowsProgramFilesCommon).getChildFile ("CLAP"));
    folders.add (juce::File::getSpecialLocation (juce::File::windowsLocalAppData).getChildFile ("Programs\\Common\\CLAP"));
   #elif JUCE_MAC
    juce::FileSearchPath folders (extra.replace (":", ";"));
    folders.add (juce::File ("/Library/Audio/Plug-Ins/CLAP"));
    folders.add (juce::File ("~/Library/Audio/Plug-Ins/CLAP"));
   #else
    juce::FileSearchPath folders (extra.replace (":", ";"));
    folders.add (juce::File ("~/.clap"));
    folders.add (juce::File ("/usr/local/lib/clap"));
    folders.add (juce::File ("/usr/lib/clap"));
   #endif

    return folders;
}

void ClapFormat::createPluginInstance (const juce::PluginDescription& wanted, double sampleRate, int blockSize, PluginCreationCallback callback)
{
    juce::String error;
    const juce::File file (wanted.fileOrIdentifier);
    const auto library = ClapLibrary::open (file, error);
    if (library == nullptr) return callback (nullptr, error);

    for (auto* d : library->descriptors())
    {
        auto description = describe (*d, file);
        if (description.uniqueId != wanted.uniqueId) continue;
        auto host = ClapHost::create (library, *d, error);
        if (host == nullptr) return callback (nullptr, error);

        auto instance = std::make_unique<ClapInstance> (std::move (host), description);
        instance->setRateAndBufferSizeDetails (sampleRate, blockSize);
        return callback (std::move (instance), {});
    }

    callback (nullptr, file.getFileName() + " no longer contains " + wanted.name);
}
}
