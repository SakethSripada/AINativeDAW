#include "LoadGuard.h"

namespace daw::plugins
{
namespace
{
juce::File folderOf (te::Engine& engine)        { return engine.getPropertyStorage().getPropertiesFile().getFile().getSiblingFile ("Loading"); }
juce::String lockNameOf (const juce::File& note) { return "AINativeDAW-" + juce::String::toHexString (note.getFullPathName().hashCode64()); }
}

LoadGuard::LoadGuard (te::Engine& engine, const juce::PluginDescription& d)
    : note (folderOf (engine).getChildFile (juce::Uuid().toString() + ".xml")), lock (lockNameOf (note))
{
    // The system lets go of the lock however the program ends, which tells a note that was left behind.
    if (lock.enter (0) && folderOf (engine).createDirectory()) d.createXml()->writeTo (note);
}

LoadGuard::~LoadGuard()                         { note.deleteFile(); }

std::vector<juce::PluginDescription> LoadGuard::takeCulprits (te::Engine& engine)
{
    std::vector<juce::PluginDescription> found;

    for (auto& file : folderOf (engine).findChildFiles (juce::File::findFiles, false, "*.xml"))
    {
        juce::InterProcessLock left (lockNameOf (file));
        if (! left.enter (0)) continue;

        if (const auto xml = juce::parseXML (file))
            if (juce::PluginDescription d; d.loadFromXml (*xml)) found.push_back (d);

        file.deleteFile();
    }

    return found;
}
}
