#include "plugins/CrashNote.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw::plugins;

TEST_CASE ("the plugin of a program file is the bundle around it", "[plugins][crash]")
{
    CHECK (crashnote::pluginOf ("/Library/Audio/Plug-Ins/VST3/Big Synth.vst3/Contents/MacOS/Big Synth") == "/Library/Audio/Plug-Ins/VST3/Big Synth.vst3");
    CHECK (crashnote::pluginOf ("C:\\VST3\\Echo.vst3") == "C:\\VST3\\Echo.vst3");
    CHECK (crashnote::pluginOf ("/home/me/.vst3/Echo.vst3/Contents/x86_64-linux/Echo.so") == "/home/me/.vst3/Echo.vst3");
    CHECK (crashnote::pluginOf ("/home/me/.clap/Echo.clap") == "/home/me/.clap/Echo.clap");
    CHECK (crashnote::pluginOf ("/home/me/.clap/Echo.so").isEmpty());
    CHECK (crashnote::pluginOf ("/usr/lib/lv2/verb.lv2/verb.so") == "/usr/lib/lv2/verb.lv2");
    CHECK (crashnote::pluginOf ("/usr/lib/libc.so.6").isEmpty());
}

TEST_CASE ("a note about a crash is read once", "[plugins][crash]")
{
    const juce::TemporaryFile place;
    const auto folder = place.getFile();
    REQUIRE (folder.createDirectory());
    REQUIRE (folder.getChildFile ("crashed-1.txt").replaceWithText ("/a/Echo.clap"));
    CHECK (crashnote::take (folder) == juce::StringArray { "/a/Echo.clap" });
    CHECK (crashnote::take (folder).isEmpty());
    folder.deleteRecursively();
}
