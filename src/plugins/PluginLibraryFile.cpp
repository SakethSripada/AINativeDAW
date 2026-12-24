#include "PluginLibrary.h"

/** What the library keeps for the next start, in a file of its own. Several copies of the program can run at the
    same time, so each change is made to what the file says at that moment. */
namespace daw::plugins
{
namespace
{
const juce::StringArray& reasonIds()
{
    static const juce::StringArray ids { "crashed", "hung", "unusable", "crashedHere" };
    return ids;
}
}

juce::File PluginLibrary::file() const
{
    return engine.getPropertyStorage().getPropertiesFile().getFile().getSiblingFile ("Plugins.xml");
}

void PluginLibrary::change (const std::function<void()>& edit)
{
    constexpr int patience = 2000;
    juce::InterProcessLock lock ("AINativeDAW-" + juce::String::toHexString (file().getFullPathName().hashCode64()));
    const bool isLocked = lock.enter (patience);        // without it this is still better than nothing

    read();
    edit();
    write();
    if (isLocked) lock.exit();
}

void PluginLibrary::read()
{
    const auto xml = juce::parseXML (file());
    if (xml == nullptr) return;

    const std::scoped_lock hold (mutex);
    favorites.clear();
    folders = juce::FileSearchPath();
    refused.clear();
    files.clear();

    for (auto* e : xml->getChildIterator())
    {
        if (e->hasTagName ("FAVORITE")) favorites.insert (e->getStringAttribute ("id"));
        else if (e->hasTagName ("FOLDER")) folders.add (juce::File (e->getStringAttribute ("path")));
        else if (e->hasTagName ("REFUSED"))
        {
            Refused r { {}, e->getStringAttribute ("stamp").getLargeIntValue(), juce::Time (e->getStringAttribute ("when").getLargeIntValue()) };
            if (const auto* d = e->getFirstChildElement(); d != nullptr && r.plugin.loadFromXml (*d)) refused[r.plugin.createIdentifierString()] = r;
        }
        else if (e->hasTagName ("FILE"))
        {
            Examined f { e->getStringAttribute ("path"), e->getStringAttribute ("format"), e->getStringAttribute ("stamp").getLargeIntValue(), {},
                         juce::Time (e->getStringAttribute ("when").getLargeIntValue()), juce::StringArray::fromLines (e->getStringAttribute ("plugins")) };
            if (const int reason = reasonIds().indexOf (e->getStringAttribute ("problem")); reason >= 0) f.problem = (Blocked::Reason) reason;
            f.detail = e->getStringAttribute ("detail");
            f.plugins.removeEmptyStrings();
            files[keyOf (f)] = f;
        }
    }

    for (auto& [key, f] : news)
        if (f) files[key] = *f; else files.erase (key);
    for (auto& id : pardoned) refused.erase (id);
}

void PluginLibrary::write()
{
    juce::XmlElement xml ("PLUGINS");
    const std::scoped_lock hold (mutex);
    for (auto& id : favorites) xml.createNewChildElement ("FAVORITE")->setAttribute ("id", id);
    for (int i = 0; i < folders.getNumPaths(); ++i) xml.createNewChildElement ("FOLDER")->setAttribute ("path", folders[i].getFullPathName());

    for (auto& [key, f] : files)
    {
        auto* e = xml.createNewChildElement ("FILE");
        e->setAttribute ("path", f.file);
        e->setAttribute ("format", f.format);
        e->setAttribute ("stamp", juce::String (f.stamp));
        e->setAttribute ("when", juce::String (f.when.toMilliseconds()));
        if (f.problem) e->setAttribute ("problem", reasonIds()[(int) *f.problem]);
        if (f.detail.isNotEmpty()) e->setAttribute ("detail", f.detail);
        if (! f.plugins.isEmpty()) e->setAttribute ("plugins", f.plugins.joinIntoString ("\n"));
    }

    for (auto& [id, r] : refused)
    {
        auto* e = xml.createNewChildElement ("REFUSED");
        e->setAttribute ("stamp", juce::String (r.stamp));
        e->setAttribute ("when", juce::String (r.since.toMilliseconds()));
        e->addChildElement (r.plugin.createXml().release());
    }

    if (! file().getParentDirectory().createDirectory() || ! xml.writeTo (file())) return;      // the next change tries again
    news.clear();
    pardoned.clear();
}
}
