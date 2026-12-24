#include "PluginCode.h"
#include "clap/ClapFormat.h"
#include <map>

#if JUCE_MAC
 #include <CoreFoundation/CoreFoundation.h>
#endif

#if JUCE_WINDOWS
 #define WIN32_LEAN_AND_MEAN
 #define NOMINMAX
 #include <windows.h>
#else
 #include <dlfcn.h>
 #include <sys/utsname.h>
#endif

namespace daw::plugins
{
namespace
{
/** What VST3 bundles call the folder for this system. */
juce::String systemFolder()
{
   #if JUCE_MAC
    return "MacOS";
   #elif JUCE_WINDOWS && JUCE_ARM
    return "arm64-win";
   #elif JUCE_WINDOWS
    return "x86_64-win";
   #else
    utsname system {};
    return uname (&system) == 0 ? juce::String (system.machine) + "-linux" : juce::String();
   #endif
}

juce::String whyNoVst3In (const juce::File& file)
{
    if (! file.exists()) return "it is not there any more";
    const auto code = codeOf (file);

    if (! code.existsAsFile())
    {
        juce::StringArray systems;
        for (const auto& entry : juce::RangedDirectoryIterator (file.getChildFile ("Contents"), false, "*", juce::File::findDirectories))
            if (const auto name = entry.getFile().getFileName(); name == "MacOS" || name.endsWith ("-win") || name.endsWith ("-linux")) systems.add (name);

        systems.removeString (systemFolder());
        systems.sort (true);
        if (systems.isEmpty()) return "there is no program in it";
        return "it is made for " + systems.joinIntoString (", ") + " and not for this system, " + systemFolder();
    }

    juce::DynamicLibrary library;
    if (! library.open (code.getFullPathName()))
    {
        const auto reason = systemError();
        return reason.isEmpty() ? juce::String ("it may be damaged or made for another system") : reason;
    }

    if (library.getFunction ("GetPluginFactory") == nullptr) return "it is not a VST3 plugin";
    return "it opens, but no instrument or effect in it could be started";
}

/** JUCE gives the system's number for an Audio Unit that doesn't start. These are the ones that say something. */
juce::String whyNoAudioUnit (juce::AudioPluginFormat& format, const juce::String& id)
{
    constexpr double anyRate = 44100;
    constexpr int anyBlock = 512;
    juce::PluginDescription description;
    description.fileOrIdentifier = id;
    description.pluginFormatName = format.getName();

    juce::String error;
    if (format.createInstanceFromDescription (description, anyRate, anyBlock, error) != nullptr) return "it started only the second time";

    static const std::map<int, const char*> known { { -3000,  "the system doesn't find its program" },
                                                    { -10875, "it could not get ready to play" },
                                                    { -66748, "the system doesn't permit it" },
                                                    { -66749, "it ended while it was started" },
                                                    { -66754, "it took too long to start" } };
    const auto number = error.fromLastOccurrenceOf ("(", false, false).getIntValue();
    if (const auto found = known.find (number); found != known.end()) return juce::String (found->second) + " (" + juce::String (number) + ")";
    return error;
}
}

juce::File codeOf (const juce::File& plugin)
{
    if (! plugin.isDirectory()) return plugin;

   #if JUCE_MAC
    juce::File code;
    const auto path = plugin.getFullPathName();

    if (auto url = CFURLCreateFromFileSystemRepresentation (nullptr, (const UInt8*) path.toRawUTF8(), (CFIndex) path.getNumBytesAsUTF8(), true))
    {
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
    }

    return code;
   #elif JUCE_WINDOWS
    return plugin.getChildFile ("Contents").getChildFile (systemFolder()).getChildFile (plugin.getFileName());
   #else
    return plugin.getChildFile ("Contents").getChildFile (systemFolder()).getChildFile (plugin.getFileNameWithoutExtension() + ".so");
   #endif
}

juce::String systemError()
{
   #if JUCE_WINDOWS
    wchar_t text[512] {};
    FormatMessageW (FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, GetLastError(), 0, text, 512, nullptr);
    return juce::String (text).trim();
   #else
    const auto* text = dlerror();
    return text != nullptr ? juce::String (juce::CharPointer_UTF8 (text)).trim() : juce::String();
   #endif
}

juce::String whyNothingIn (juce::AudioPluginFormat& format, const juce::String& fileOrId)
{
    if (const auto* clap = dynamic_cast<const clap::ClapFormat*> (&format)) return clap->whyNothingWasFound();
    if (format.getName() == "VST3") return whyNoVst3In (juce::File::createFileWithoutCheckingPath (fileOrId));
    if (format.getName() == "AudioUnit") return whyNoAudioUnit (format, fileOrId);
    return {};
}
}
