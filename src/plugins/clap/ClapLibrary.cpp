#include "ClapLibrary.h"
#include "plugins/PluginCode.h"
#include <map>
#include <mutex>

namespace daw::plugins::clap
{
std::shared_ptr<ClapLibrary> ClapLibrary::open (const juce::File& file, juce::String& error)
{
    static std::mutex mutex;
    static std::map<juce::String, std::weak_ptr<ClapLibrary>> opened;

    const std::scoped_lock hold (mutex);
    auto& known = opened[file.getFullPathName()];
    if (auto library = known.lock()) return library;

    const std::shared_ptr<ClapLibrary> library (new ClapLibrary());
    const auto code = codeOf (file);

    if (! code.existsAsFile())
    {
        error = file.exists() ? "there is no program for this system in it" : "it is not there any more";
        return {};
    }

    if (! library->library.open (code.getFullPathName()))
    {
        const auto reason = systemError();
        error = reason.isEmpty() ? juce::String ("it may be damaged or made for another system") : reason;
        return {};
    }

    auto* entry = static_cast<const clap_plugin_entry*> (library->library.getFunction ("clap_entry"));
    if (entry == nullptr || ! clap_version_is_compatible (entry->clap_version))
    {
        error = "it is not a CLAP plugin that can be used here";
        return {};
    }

    if (! entry->init (file.getFullPathName().toRawUTF8()))
    {
        error = "it could not be started";
        return {};
    }

    library->entry = entry;
    library->plugins = static_cast<const clap_plugin_factory*> (entry->get_factory (CLAP_PLUGIN_FACTORY_ID));

    if (library->plugins == nullptr)
    {
        error = "there are no plugins in it";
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
