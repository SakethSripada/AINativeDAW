#pragma once

#include <clap/clap.h>
#include <juce_core/juce_core.h>

namespace daw::plugins::clap
{
/** One .clap file that is loaded. Everything that uses it shares it, because a plugin's code may be
    started only once. */
class ClapLibrary
{
public:
    /** Null, with the reason, if the file can't be used. */
    static std::shared_ptr<ClapLibrary> open (const juce::File&, juce::String& error);

    ~ClapLibrary();

    const clap_plugin_factory& factory() const          { return *plugins; }
    std::vector<const clap_plugin_descriptor*> descriptors() const;

private:
    ClapLibrary() = default;

    juce::DynamicLibrary library;
    const clap_plugin_entry* entry = nullptr;
    const clap_plugin_factory* plugins = nullptr;
};
}
