#include "PluginCheck.h"
#include "engine/EngineHost.h"
#include "platform/MessageThread.h"
#include "plugins/PluginLibrary.h"
#include <cstdio>

/** Puts installed plugins through what a song asks of them, for whoever changes how they are hosted or
    wants to know why one doesn't work. Each check that fails prints a line.

        daw_plugin_check --scan [folder]        looks for plugins first
        daw_plugin_check --list                 prints the name of every plugin, for scripts that run one at a time
        daw_plugin_check <name> [--window]      checks one; with --window also its own window */
int main (int count, char** arguments)
{
    // What JUCE asks to see whether it may handle errors of the X server, which would end this program otherwise.
    juce::JUCEApplicationBase::createInstance = []() -> juce::JUCEApplicationBase* { return nullptr; };
    daw::MessageThread messageThread;
    juce::StringArray all;
    for (int i = 1; i < count; ++i) all.add (juce::String::fromUTF8 (arguments[i]));

    if (daw::plugins::startScanProcess (all.joinIntoString (" ")))
    {
        messageThread.run();
        return 0;
    }

    const auto engine = daw::createEngine ("AINativeDAW-plugin-check");
    auto& library = daw::plugins::PluginLibrary::of (*engine);

    if (all[0] == "--scan")
    {
        daw::plugins::ScanOptions options;
        if (all.size() > 1) options.folders = juce::FileSearchPath (all[1]);
        std::printf ("%s\n", library.scanNow (options).toString().c_str());
        for (auto& b : library.blocked()) std::printf ("blocked %s: %s\n", b.file.toRawUTF8(), b.explanation().c_str());
        return 0;
    }

    if (all[0] == "--list")
    {
        for (auto& d : library.inEveryFormat()) std::printf ("%s\t%s\t%s\t%s\n", d.createIdentifierString().toRawUTF8(), d.name.toRawUTF8(), d.manufacturerName.toRawUTF8(), d.pluginFormatName.toRawUTF8());
        return 0;
    }

    const auto plugin = library.find (all[0].toStdString());
    if (! plugin)
    {
        std::printf ("%s\n", plugin.error().message.c_str());
        return 2;
    }

    daw::test::PluginCheck check (*engine, *plugin);
    check.run();
    if (all.contains ("--window")) check.runWindow();
    std::printf ("\nCHECKED %s\n", check.summary().c_str());
    for (auto& f : check.failures()) std::printf ("    FAILED %s\n", f.c_str());
    return check.failures().empty() ? 0 : 1;
}
