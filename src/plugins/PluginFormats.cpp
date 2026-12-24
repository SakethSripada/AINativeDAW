#include "PluginFormats.h"
#include "clap/ClapFormat.h"
#include <juce_audio_processors_headless/format_types/juce_LV2Resources.h>

#if JUCE_LINUX || JUCE_BSD
 #include <dlfcn.h>
 #include <link.h>
#endif

namespace daw::plugins
{
namespace
{
/** The part of the LV2 standard that says what kinds of plugins there are, as files. The library that reads
    them looks at them again with every search, so they stay until the program ends. */
struct Lv2Kinds
{
    juce::File folder = juce::File::createTempFile ({});

    Lv2Kinds()
    {
        for (const auto& bundle : juce::lv2::Bundle::getAllBundles())
        {
            const auto place = folder.getChildFile (bundle.name + juce::String (".lv2"));
            if (juce::String (bundle.name) != "core" || ! place.createDirectory()) continue;
            for (const auto& file : bundle.contents) place.getChildFile (file.name).replaceWithText (file.contents);
        }
    }

    ~Lv2Kinds()     { folder.deleteRecursively(); }
};
}

const juce::StringArray& formatNames()
{
    static const juce::StringArray names { "VST3", clap::ClapFormat::name, "AudioUnit", "LV2" };
    return names;
}

int preferenceOf (const juce::String& format)
{
    const int place = formatNames().indexOf (format);
    return place >= 0 ? place : formatNames().size();
}

std::unique_ptr<juce::AudioPluginFormat> createFormat (const juce::String& name)
{
    if (name == clap::ClapFormat::name) return std::make_unique<clap::ClapFormat>();
    if (name == "VST3") return std::make_unique<juce::VST3PluginFormat>();
    if (name == "LV2")
    {
        std::unique_ptr<juce::AudioPluginFormat> format = std::make_unique<juce::LV2PluginFormat>();
        readLv2Kinds (*format);
        return format;
    }
   #if JUCE_PLUGINHOST_AU && JUCE_MAC
    if (name == "AudioUnit") return std::make_unique<juce::AudioUnitPluginFormat>();
   #endif
    return {};
}

void keepLv2CodeLoaded()
{
   #if JUCE_LINUX || JUCE_BSD
    std::vector<std::string> files;
    dl_iterate_phdr ([] (dl_phdr_info* info, size_t, void* list)
    {
        if (const std::string file (info->dlpi_name); file.find (".lv2/") != std::string::npos) static_cast<std::vector<std::string>*> (list)->push_back (file);
        return 0;
    }, &files);
    for (auto& file : files) dlopen (file.c_str(), RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE);
   #endif
}

void readLv2Kinds (juce::AudioPluginFormat& format)
{
    if (format.getName() != "LV2") return;
    static const Lv2Kinds kinds;
    format.searchPathsForPlugins (juce::FileSearchPath (kinds.folder.getFullPathName()), false, false);
}
}
