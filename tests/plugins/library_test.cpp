#include "EngineFixture.h"
#include "commands/PluginCommands.h"
#include "commands/PluginLibraryCommands.h"
#include "commands/Query.h"
#include "plugins/LoadGuard.h"
#include "plugins/PluginLibrary.h"
#include "PendingMessages.h"
#include <catch2/matchers/catch_matchers_string.hpp>

using namespace daw;
using namespace daw::plugins;
using Catch::Matchers::ContainsSubstring;

namespace
{
/** A folder with the plugins that a test puts there. */
struct Fixture : test::EngineFixture
{
    juce::File folder = juce::File::createTempFile ("plugins");
    PluginLibrary& library = PluginLibrary::of (*engine);

    Fixture()               { REQUIRE (folder.createDirectory()); library.forgetAll(); }
    ~Fixture()              { library.forgetAll(); folder.deleteRecursively(); }

    juce::File put (const char* name) const
    {
        const auto file = folder.getChildFile (name);
        const juce::File plugin (DAW_TEST_CLAP);
        REQUIRE ((plugin.isDirectory() ? plugin.copyDirectoryTo (file) : plugin.copyFileTo (file)));
        return file;
    }

    ScanResult scan (ScanOptions options = {})
    {
        options.folders = juce::FileSearchPath (folder.getFullPathName());
        options.includeUsualFolders = false;
        return library.scanNow (options);
    }

    juce::StringArray names() const
    {
        juce::StringArray list;
        for (auto& d : library.installed()) list.add (d.name);
        return list;
    }
};
}

TEST_CASE_METHOD (Fixture, "a scan survives plugins that crash, hang or are damaged, and says so", "[plugins][scan]")
{
    put ("crash.clap");
    put ("fussy.clap");
    put ("good.clap");
    put ("hang.clap");
    REQUIRE (folder.getChildFile ("noise.clap").replaceWithText ("this is not a program"));
    REQUIRE (folder.getChildFile ("empty.vst3").createDirectory());
    REQUIRE (folder.getChildFile ("other.vst3/Contents/sparc-win").createDirectory());
    REQUIRE (folder.getChildFile ("words.vst3").replaceWithText ("this is not a program"));

    const auto start = juce::Time::getMillisecondCounter();
    const auto found = scan ({ .limit = std::chrono::seconds (2) });
    CHECK (juce::Time::getMillisecondCounter() - start < 6000);         // only the one that hangs is waited for
    CHECK (names() == juce::StringArray { "Test Echo", "Test Tone" });
    CHECK (found.added.size() == 2);
    CHECK (found.blocked.size() == 7);

    std::map<juce::String, Blocked::Reason> reasons;
    for (auto& b : library.blocked()) reasons[b.name] = b.reason;
    CHECK (reasons.size() == 7);
    CHECK ((int) reasons["crash"] == (int) Blocked::Reason::crashed);
    CHECK ((int) reasons["hang"] == (int) Blocked::Reason::hung);
    CHECK ((int) reasons["fussy"] == (int) Blocked::Reason::unusable);
    CHECK ((int) reasons["noise"] == (int) Blocked::Reason::unusable);
    CHECK ((int) reasons["empty"] == (int) Blocked::Reason::unusable);

    // Each says why. The words of the system differ from one to the next.
    for (auto& b : library.blocked())
    {
        INFO (b.name << ": " << b.explanation());
        if (b.reason == Blocked::Reason::unusable) CHECK (b.detail.isNotEmpty());
        if (b.name == "empty") CHECK (b.detail == "there is no program in it");
        if (b.name == "other") CHECK (b.detail.startsWith ("it is made for sparc-win and not for this system, "));
    }

    SECTION ("nothing is examined twice until its file changes")
    {
        const auto before = juce::Time::getMillisecondCounter();
        CHECK (scan ({ .limit = std::chrono::seconds (2) }).toString() == "nothing new");
        CHECK (juce::Time::getMillisecondCounter() - before < 1000);      // the one that hangs would take longer

        REQUIRE (folder.getChildFile ("fussy.clap").setLastModificationTime (juce::Time::getCurrentTime() + juce::RelativeTime::minutes (1)));
        CHECK (scan ({ .limit = std::chrono::seconds (2) }).blocked == juce::StringArray { "fussy" });
    }

    SECTION ("a blocked plugin can be tried again")
    {
        put ("mended.clap");
        CHECK_FALSE (library.unblock ("e"));                    // could be several
        CHECK (library.unblock ("fussy"));
        CHECK (library.blocked().size() == 6);
        CHECK (scan ({ .limit = std::chrono::seconds (2) }).blocked == juce::StringArray { "fussy" });
    }

    SECTION ("everything is remembered for the next start")
    {
        PluginLibrary other (*engine);
        CHECK (other.blocked().size() == 7);
        CHECK (other.installed().size() == 2);
    }
}

TEST_CASE_METHOD (Fixture, "plugins that were uninstalled go, and a search in the background says when it is done", "[plugins][scan]")
{
    const auto file = put ("good.clap");
    library.setUserFolders (juce::FileSearchPath (folder.getFullPathName()));
    scan();
    REQUIRE (names().size() == 2);
    REQUIRE (file.deleteRecursively());

    int news = 0;
    struct Listener final : juce::ChangeListener { int& count; explicit Listener (int& c) : count (c) {} void changeListenerCallback (juce::ChangeBroadcaster*) override { ++count; } } listener { news };
    library.addChangeListener (&listener);
    library.startScan ({ .limit = std::chrono::seconds (5) });
    CHECK (library.isScanning());
    const auto start = juce::Time::getMillisecondCounter();
    while (library.isScanning() && juce::Time::getMillisecondCounter() - start < 60000) test::handleMessagesFor (20);
    library.removeChangeListener (&listener);

    CHECK_FALSE (library.isScanning());
    CHECK (news > 0);
    CHECK (library.lastResult().removed.size() == 2);
    CHECK_FALSE (names().contains ("Test Tone"));
}

TEST_CASE_METHOD (Fixture, "two copies of the program keep each other's changes", "[plugins]")
{
    PluginLibrary other (*engine);
    library.setUserFolders (juce::FileSearchPath (folder.getFullPathName()));

    juce::PluginDescription crashed;
    crashed.name = "Old Reverb";
    crashed.pluginFormatName = "VST3";
    crashed.fileOrIdentifier = folder.getChildFile ("Old Reverb.vst3").getFullPathName();
    other.refuse (crashed);
    CHECK (other.userFolders().getNumPaths() == 1);

    const PluginLibrary next (*engine);
    CHECK (next.userFolders().getNumPaths() == 1);
    CHECK (next.blocked().size() == 1);
}

TEST_CASE_METHOD (Fixture, "plugins go with their folder, and when nobody recorded where they were", "[plugins][scan]")
{
    put ("good.clap");
    library.setUserFolders (juce::FileSearchPath (folder.getFullPathName()));
    juce::PluginDescription old;
    old.name = "Gone Synth";
    old.pluginFormatName = "VST3";
    old.fileOrIdentifier = "/nowhere/Gone Synth.vst3";
    engine->getPluginManager().knownPluginList.addType (old);

    library.scanNow ({ .limit = std::chrono::seconds (5) });
    CHECK (names().contains ("Test Tone"));
    CHECK_FALSE (names().contains ("Gone Synth"));

    library.setUserFolders ({});
    CHECK_FALSE (names().contains ("Test Tone"));
}

#if ! JUCE_WINDOWS
TEST_CASE_METHOD (Fixture, "links in plugin folders are followed once", "[plugins][scan]")
{
    const auto inner = folder.getChildFile ("inner");
    REQUIRE (inner.createDirectory());
    REQUIRE (folder.createSymbolicLink (inner.getChildFile ("again"), false));
    REQUIRE (folder.getChildFile ("noise.clap").replaceWithText ("this is not a program"));
    CHECK (scan().blocked.size() == 1);
    CHECK (library.blocked().size() == 1);
}
#endif

TEST_CASE_METHOD (Fixture, "a search is started, watched and stopped by commands", "[plugins][scan]")
{
    put ("hang.clap");
    commands::Session session (newProject());
    REQUIRE (session.run ("plugin.folder('" + folder.getFullPathName().toStdString() + "'); plugin.scan()", {}));
    CHECK (library.isScanning());
    CHECK_THAT (session.run ("plugin.scan()", {}).error().message, ContainsSubstring ("running already"));
    REQUIRE (session.run ("plugin.scan(stop=on)", {}));
    CHECK_FALSE (library.isScanning());
    CHECK_THAT (*commands::read (session, "plugins.scan"), ContainsSubstring ("not running"));
    CHECK (library.blocked().empty());
}

TEST_CASE_METHOD (Fixture, "a plugin that took the program down isn't loaded again until the user wants it", "[plugins]")
{
    put ("good.clap");
    scan();
    commands::Session session (newProject());
    REQUIRE (session.run ("k = track.add('Keys'); d = device.add(k, 'Test Tone'); d.Level = 50%; device.add(k, 'Test Echo')", {}));
    const auto saved = [&] { session.project().edit().flushState(); return session.project().edit().state.createCopy(); }();
    const auto notes = engine->getPropertyStorage().getPropertiesFile().getFile().getSiblingFile ("Loading");

    // What is left of a program that ended while it loaded Test Tone.
    const auto tone = *library.find ("Test Tone");
    juce::String note;
    {
        const LoadGuard guard (*engine, tone);
        for (auto& file : notes.findChildFiles (juce::File::findFiles, false, "*.xml"))
            if (file.loadFileAsString().contains ("Test Tone")) note = file.loadFileAsString();
        REQUIRE (note.isNotEmpty());
    }

    REQUIRE (notes.getChildFile ("15-1.xml").replaceWithText (note));
    PluginLibrary next (*engine);
    CHECK_FALSE (notes.getChildFile ("15-1.xml").exists());

    // What this program is loading itself is nobody's fault yet.
    {
        const LoadGuard guard (*engine, tone);
        CHECK (LoadGuard::takeCulprits (*engine).empty());
        CHECK (notes.getNumberOfChildFiles (juce::File::findFiles, "*.xml") == 1);

        // The next program with the same number leaves a note alone that nobody has read yet.
        const auto number = notes.findChildFiles (juce::File::findFiles, false, "*.xml")[0].getFileName().upToFirstOccurrenceOf ("-", false, false);
        REQUIRE (notes.getChildFile (number + "-1.xml").replaceWithText (note));
        { const LoadGuard again (*engine, tone); }
        CHECK (notes.getChildFile (number + "-1.xml").loadFileAsString() == note);
        notes.getChildFile (number + "-1.xml").deleteFile();
    }

    REQUIRE (next.blocked().size() == 1);
    CHECK (next.blocked().front().name == "Test Tone");
    CHECK_THAT (next.blocked().front().explanation(), ContainsSubstring ("crashed this program"));

    // The project opens without it, and keeps its settings.
    library.refuse (tone);
    commands::Session opened (openProject (*engine, saved));
    CHECK_THAT (*commands::read (opened, "d1"), ContainsSubstring ("crashed this program"));
    CHECK_THAT (*commands::read (opened, "d2.params"), ContainsSubstring ("Level"));
    CHECK (library.installed().size() == 1);
    scan();
    CHECK (library.installed().size() == 1);

    // It comes back where it was.
    REQUIRE (library.unblock ("tone"));
    scan();
    CHECK (*commands::read (opened, "d1.Level") == "r0\nd1.Level=\"50 %\"");
}

TEST_CASE_METHOD (Fixture, "a song that is opened without its plugins says which, and why", "[plugins]")
{
    put ("good.clap");
    scan();
    commands::Session session (newProject());
    REQUIRE (session.run ("k = track.add('Keys'); device.add(k, 'Test Tone')", {}));
    CHECK (commands::whatIsNotLoaded (session.project()).empty());
    const auto save = [&] { session.project().edit().flushState(); return session.project().edit().state.createCopy(); };
    const auto one = save();
    REQUIRE (session.run ("device.add(t1, 'Test Tone')", {}));
    const auto twice = save();
    REQUIRE (session.run ("device.add(t1, 'Test Echo')", {}));
    const auto both = save();

    // Windows lets nobody delete a plugin that is loaded, only move it.
    const auto elsewhere = folder.getSiblingFile (folder.getFileName() + " elsewhere");
    REQUIRE (elsewhere.createDirectory());
    REQUIRE (folder.getChildFile ("good.clap").moveFileTo (elsewhere.getChildFile ("good.clap")));
    scan();
    const auto said = [&] (const juce::ValueTree& state) { return commands::whatIsNotLoaded (*openProject (*engine, state)); };
    CHECK (said (one) == "Test Tone isn't loaded; it may not be installed. Its settings are kept");
    CHECK (said (twice) == "Test Tone isn't loaded; it may not be installed. Its settings are kept");
    CHECK (said (both) == "Test Tone and Test Echo aren't loaded; they may not be installed. Their settings are kept");
    elsewhere.deleteRecursively();
}

TEST_CASE_METHOD (Fixture, "plugins are listed by maker, kind and format", "[plugins]")
{
    put ("good.clap");
    commands::Session session (newProject());
    CHECK_THAT (*commands::read (session, "plugins"), ContainsSubstring ("plugin.scan()"));
    scan();

    CHECK_THAT (*commands::read (session, "plugins('delay')"), ContainsSubstring ("\"Test Echo\" by \"Test Company\", delay, CLAP") && ! ContainsSubstring ("Tone"));
    CHECK_THAT (*commands::read (session, "plugins('company instrument')"), ContainsSubstring ("Test Tone") && ! ContainsSubstring ("Echo"));

    CHECK (library.find ("test tone clap")->pluginFormatName == "CLAP");
    CHECK (library.find ("company test tone")->name == "Test Tone");
    CHECK_FALSE (library.find ("test"));
}

TEST_CASE ("categories of every format become kinds", "[plugins]")
{
    const auto kind = [] (const char* category, bool isInstrument = false)
    {
        juce::PluginDescription d;
        d.category = category;
        d.isInstrument = isInstrument;
        return nameOf (kindOf (d));
    };

    CHECK (kind ("Fx|Dynamics") == "Dynamics");
    CHECK (kind ("audio-effect|compressor|stereo") == "Dynamics");
    CHECK (kind ("Fx|EQ") == "Equalizers");
    CHECK (kind ("Fx|Reverb") == "Reverb");
    CHECK (kind ("Instrument|Synth", true) == "Instruments");
    CHECK (kind ("Instrument|Sampler", true) == "Samplers");
    CHECK (kind ("instrument|drum-machine", true) == "Drums");
    CHECK (kind ("note-effect") == "Note effects");
    CHECK (kind ("Fx") == "Other effects");
}
