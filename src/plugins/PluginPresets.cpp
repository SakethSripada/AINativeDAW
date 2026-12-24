#include "PluginPresets.h"
#include "clap/ClapInstance.h"

namespace daw::plugins
{
namespace
{
constexpr const char* vst3Extension = ".vstpreset", *ownExtension = ".pluginpreset";

/** The folder for the plugin's maker and name in this one. Neither may lead anywhere else, whatever a plugin calls itself. */
juce::File folderIn (const juce::File& parent, const juce::PluginDescription& d)
{
    const auto toName = [] (const juce::String& text)
    {
        const auto name = juce::File::createLegalFileName (text).trimCharactersAtStart (".~ ");
        return name.isEmpty() ? juce::String ("Unknown") : name;
    };

    return parent.getChildFile (toName (d.manufacturerName)).getChildFile (toName (d.name));
}

/** Where VST3 presets are by convention, the user's own first. */
std::vector<juce::File> vst3PresetFolders()
{
    using File = juce::File;
   #if JUCE_WINDOWS
    return { File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("VST3 Presets"),
             File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("VST3 Presets"),
             File::getSpecialLocation (File::commonApplicationDataDirectory).getChildFile ("VST3 Presets") };
   #elif JUCE_MAC
    return { File ("~/Library/Audio/Presets"), File ("/Library/Audio/Presets") };
   #else
    return { File ("~/.vst3/presets"), File ("/usr/share/vst3/presets"), File ("/usr/local/share/vst3/presets") };
   #endif
}

bool isVst3 (const te::ExternalPlugin& p)       { return p.desc.pluginFormatName == "VST3"; }

/** Settings of other formats say nothing about whose they are, so each has a folder. */
juce::File ownFolder (const te::ExternalPlugin& p)
{
    return folderIn (p.engine.getPropertyStorage().getPropertiesFile().getFile().getSiblingFile ("Plugin presets").getChildFile (p.desc.pluginFormatName), p.desc);
}

juce::File fileFor (const te::ExternalPlugin& p, const juce::String& name)
{
    const auto folder = isVst3 (p) ? folderIn (vst3PresetFolders().front(), p.desc) : ownFolder (p);
    return folder.getChildFile (name + (isVst3 (p) ? vst3Extension : ownExtension));
}
}

bool saysWhatItIs (const juce::String& name)
{
    const auto word = name.trim().trimCharactersAtEnd ("0123456789").trimEnd().trimCharactersAtEnd ("#:").trimEnd();
    if (word.length() == name.trim().length()) return word.isNotEmpty();
    return word.isNotEmpty() && ! juce::StringArray { "Program", "Prog", "Preset", "Patch", "Bank", "Default" }.contains (word, true);
}

std::vector<PluginPreset> presetsOf (const te::ExternalPlugin& plugin)
{
    std::vector<PluginPreset> list;
    auto* instance = plugin.getAudioPluginInstance();
    if (instance == nullptr) return list;

    std::vector<juce::File> folders;
    if (isVst3 (plugin)) for (auto& f : vst3PresetFolders()) folders.push_back (folderIn (f, plugin.desc));
    else                 folders.push_back (ownFolder (plugin));

    for (auto& folder : folders)
        for (const auto& entry : juce::RangedDirectoryIterator (folder, true, isVst3 (plugin) ? "*.vstpreset" : "*.pluginpreset"))
            list.push_back ({ entry.getFile().getFileNameWithoutExtension(), -1, entry.getFile() });

    std::sort (list.begin(), list.end(), [] (auto& a, auto& b) { return a.name.compareNatural (b.name) < 0; });

    if (const int count = instance->getNumPrograms(); count > 1)
        for (int i = 0; i < count; ++i)
            if (const auto name = instance->getProgramName (i).trim(); saysWhatItIs (name)) list.push_back ({ name, i });

    return list;
}

Result<PluginPreset> findPreset (const te::ExternalPlugin& plugin, std::string_view text)
{
    const juce::String wanted (juce::CharPointer_UTF8 (std::string (text).c_str()));
    const auto all = presetsOf (plugin);
    std::vector<const PluginPreset*> found;

    for (auto& p : all)
    {
        if (p.name.equalsIgnoreCase (wanted)) return p;
        if (p.name.containsIgnoreCase (wanted)) found.push_back (&p);
    }

    if (found.size() == 1) return *found.front();
    const auto name = plugin.getName().toStdString();
    if (all.empty()) return Error { name + " has no presets that can be chosen from outside its own window" };
    if (found.empty()) return Error { name + " has no preset '" + std::string (text) + "'" };

    std::string list;
    for (std::size_t i = 0; i < std::min<std::size_t> (found.size(), 8); ++i) list += (i == 0 ? "" : ", ") + found[i]->name.toStdString();
    return Error { "'" + std::string (text) + "' could be " + list + (found.size() > 8 ? " and others" : "") };
}

Status loadPreset (te::ExternalPlugin& plugin, const PluginPreset& preset)
{
    auto* instance = plugin.getAudioPluginInstance();
    if (instance == nullptr) return Error { plugin.getName().toStdString() + " isn't loaded" };
    plugin.deliverNewValues();

    // Some plugins take what they load in with the next block.
    const juce::ScopeGuard hasLoaded { [&] { plugin.setHasNewValues(); } };

    if (preset.program >= 0)
    {
        instance->setCurrentProgram (preset.program);
        return Ok {};
    }

    juce::MemoryBlock data;
    if (! preset.file.loadFileAsData (data) || data.isEmpty()) return Error { preset.file.getFullPathName().toStdString() + " could not be read" };

    if (auto* vst3 = instance->getVST3Client())
    {
        if (! vst3->setPreset (data)) return Error { plugin.getName().toStdString() + " refused the preset " + preset.name.toStdString() };
        return Ok {};
    }

    plugin.setSettings (data);
    if (auto* clap = dynamic_cast<clap::ClapInstance*> (instance); clap != nullptr && ! clap->hasTakenSettings())
        return Error { plugin.getName().toStdString() + " refused the preset " + preset.name.toStdString() + "; its file may be damaged" };
    return Ok {};
}

Status savePreset (te::ExternalPlugin& plugin, const juce::String& name)
{
    auto* instance = plugin.getAudioPluginInstance();
    if (instance == nullptr) return Error { plugin.getName().toStdString() + " isn't loaded" };
    plugin.deliverNewValues();
    if (name.trim().isEmpty()) return Error { "the preset needs a name" };
    if (juce::File::createLegalFileName (name) != name || name.startsWithChar ('.') || name.startsWithChar ('~') || name.length() > 100)
        return Error { "'" + name.toStdString() + "' can't be the name of a file; leave out / \\ : * ? \" < > | and the like, and . or ~ at the start" };

    juce::MemoryBlock data;
    if (auto* vst3 = instance->getVST3Client()) data = vst3->getPreset();
    else                                        data = plugin.getSettings();
    if (data.isEmpty()) return Error { plugin.getName().toStdString() + " has nothing to save" };

    const auto file = fileFor (plugin, name);
    if (file.existsAsFile()) return Error { "there is a preset '" + name.toStdString() + "' already" };
    if (file.getParentDirectory().createDirectory().failed() || ! file.replaceWithData (data.getData(), data.getSize()))
        return Error { file.getFullPathName().toStdString() + " could not be written" };
    return Ok {};
}
}
