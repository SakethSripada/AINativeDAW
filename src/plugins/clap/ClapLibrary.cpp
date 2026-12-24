#include "ClapLibrary.h"
#include <map>
#include <mutex>

#if JUCE_MAC
 #include <CoreFoundation/CoreFoundation.h>
#endif

namespace daw::plugins::clap
{
namespace
{
/** On a Mac a plugin is a bundle, and its code a file inside with a name of its own. */
juce::File codeOf (const juce::File& file)
{
   #if JUCE_MAC
    const auto path = file.getFullPathName();
    if (auto url = CFURLCreateFromFileSystemRepresentation (nullptr, (const UInt8*) path.toRawUTF8(), (CFIndex) path.getNumBytesAsUTF8(), true))
    {
        juce::File code;

        if (auto bundle = CFBundleCreate (nullptr, url))
        {
            if (auto executable = CFBundleCopyExecutableURL (bundle))
            {
                UInt8 text[4096] {};
                if (CFURLGetFileSystemRepresentation (executable, true, text, sizeof (text))) code = juce::File (juce::CharPointer_UTF8 ((const char*) text));
                CFRelease (executable);
            }

            CFRelease (bundle);
        }

        CFRelease (url);
        return code;
    }
   #endif

    return file;
}
}

std::shared_ptr<ClapLibrary> ClapLibrary::open (const juce::File& file, juce::String& error)
{
    static std::mutex mutex;
    static std::map<juce::String, std::weak_ptr<ClapLibrary>> opened;

    const std::scoped_lock hold (mutex);
    auto& known = opened[file.getFullPathName()];
    if (auto library = known.lock()) return library;

    const std::shared_ptr<ClapLibrary> library (new ClapLibrary());
    const auto code = codeOf (file);

    if (! code.existsAsFile() || ! library->library.open (code.getFullPathName()))
    {
        error = file.getFileName() + (file.exists() ? " could not be loaded; it may be made for another system" : " is not there any more");
        return {};
    }

    auto* entry = static_cast<const clap_plugin_entry*> (library->library.getFunction ("clap_entry"));
    if (entry == nullptr || ! clap_version_is_compatible (entry->clap_version))
    {
        error = file.getFileName() + " is not a CLAP plugin that can be used here";
        return {};
    }

    if (! entry->init (file.getFullPathName().toRawUTF8()))
    {
        error = file.getFileName() + " could not be started";
        return {};
    }

    library->entry = entry;
    library->plugins = static_cast<const clap_plugin_factory*> (entry->get_factory (CLAP_PLUGIN_FACTORY_ID));

    if (library->plugins == nullptr)
    {
        error = file.getFileName() + " has no plugins in it";
        return {};
    }

    known = library;
    return library;
}

ClapLibrary::~ClapLibrary()
{
    if (entry != nullptr) entry->deinit();
}

std::vector<const clap_plugin_descriptor*> ClapLibrary::descriptors() const
{
    std::vector<const clap_plugin_descriptor*> list;
    for (std::uint32_t i = 0; i < plugins->get_plugin_count (plugins); ++i)
        if (const auto* d = plugins->get_plugin_descriptor (plugins, i); d != nullptr && d->id != nullptr && d->name != nullptr) list.push_back (d);
    return list;
}
}
