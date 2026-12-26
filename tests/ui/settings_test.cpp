#include "../PretendCards.h"
#include "UiFixture.h"
#include "app/SettingsStore.h"
#include "sampled/TestSounds.h"
#include "ui/shell/AudioSettings.h"
#include "ui/shell/CreditsPanel.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;

TEST_CASE ("settings are kept from one start to the next, and nothing is open to agents at first", "[settings]")
{
    const juce::TemporaryFile file (".xml");
    const juce::PropertiesFile::Options options;

    Settings chosen;
    chosen.autosaveSeconds = 300;
    chosen.agentsMayConnect = false;
    chosen.agentsMayApply = false;
    chosen.staysWhereStopped = true;
    chosen.motion = motion::Setting::reduced;
    chosen.sampleFolders = { juce::File::getCurrentWorkingDirectory(), juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String::fromUTF8 ("Dr\xc3\xbcms; new")) };

    {
        juce::PropertiesFile properties (file.getFile(), options);
        CHECK (app::loadSettings (properties) == Settings());
        CHECK (Settings().exportFolders.empty());
        app::saveSettings (properties, chosen);
    }

    CHECK (app::loadSettings (juce::PropertiesFile (file.getFile(), options)) == chosen);
}

TEST_CASE ("a choice in the settings window takes effect at once", "[ui][settings]")
{
    LookAndFeel lookAndFeel;
    juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
    std::vector<Settings> reported;
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory);

    SettingsPanel::Host host;
    host.changed = [&] (const Settings& s) { reported.push_back (s); };
    host.chooseFolder = [&] (std::function<void (juce::File)> chosen) { chosen (folder); };
    host.agents = [] { return std::vector<std::string> { "claude-code" }; };

    {
        SettingsPanel panel ({}, std::move (host), std::make_unique<juce::Component>());
        panel.showPage (SettingsPanel::agents);

        const std::function<juce::Component* (juce::Component&, const juce::String&)> find = [&] (juce::Component& parent, const juce::String& title) -> juce::Component*
        {
            for (auto* child : parent.getChildren())
            {
                if (child->getTitle() == title) return child;
                if (auto* c = find (*child, title)) return c;
            }
            return nullptr;
        };

        auto* permission = find (panel, "Changes");
        REQUIRE (permission != nullptr);
        test::UiFixture::click (*permission, { permission->getWidth() - 10, 10 });
        REQUIRE (reported.size() == 1);
        CHECK_FALSE (reported.back().agentsMayApply);

        auto* exports = dynamic_cast<FolderList*> (find (panel, "Export files to"));
        REQUIRE (exports != nullptr);
        exports->onAdd();
        CHECK (reported.back().exportFolders == std::vector { folder });
        exports->onAdd();
        CHECK (reported.size() == 2);       // it is there already

        panel.showPage (SettingsPanel::general);
        auto* stopping = find (panel, "When stopped");
        REQUIRE (stopping != nullptr);
        test::UiFixture::click (*stopping, { stopping->getWidth() - 10, 10 });
        CHECK (reported.back().staysWhereStopped);
    }

    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST_CASE ("the settings have what connects an agent, for each program", "[ui][settings]")
{
    using Client = AgentSetup::Client;
    const auto bridge = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("My Apps").getChildFile ("daw-mcp");
    CHECK (AgentSetup::textFor (Client::claudeCode, bridge) == "claude mcp add --scope user spritzdaw -- \"" + bridge.getFullPathName() + "\"");

    for (auto c : { Client::claudeDesktop, Client::cursor, Client::other })
    {
        const auto settings = juce::JSON::parse (AgentSetup::textFor (c, bridge));
        CHECK (settings["mcpServers"]["spritzdaw"]["command"].toString() == bridge.getFullPathName());
    }

    // A Mac runs a program that was just downloaded from a folder that is gone the next time.
    CHECK (AgentSetup::bridgeBeside (juce::File ("/private/var/folders/x/AppTranslocation/1/d/SpritzDAW.app/Contents/MacOS/SpritzDAW")).getFullPathName().startsWith ("/Applications/SpritzDAW.app/"));
}

TEST_CASE ("the window with the credits names who made each sound", "[ui][sounds]")
{
    const sampled::test::Folder folder ("credits");
    sampled::test::writeTonePack (folder);
    sampled::setPackFolder (folder.path);
    CHECK (CreditsPanel::contents().contains ("Tones by Nobody, CC0-1.0"));
    sampled::setPackFolder ({});

    const auto* action = findAction (Action::soundCredits);
    REQUIRE (action != nullptr);
    CHECK (juce::String (action->menu) == "Help");
}

TEST_CASE ("the audio page offers what the sound card has, and changes it at once", "[ui][settings]")
{
    const auto engine = test::createTestEngine();
    auto& devices = engine->getDeviceManager().deviceManager;
    devices.addAudioDeviceType (std::make_unique<test::Cards>());
    devices.setCurrentAudioDeviceType ("Pretend", true);
    juce::AudioDeviceManager::AudioDeviceSetup setup;
    setup.outputDeviceName = "Speakers";
    REQUIRE (devices.initialise (0, 2, nullptr, false, {}, &setup).isEmpty());

    LookAndFeel lookAndFeel;
    juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
    {
        AudioSettings page (*engine);
        page.setSize (528, 420);
        const std::function<Dropdown* (juce::Component&, const juce::String&)> find = [&] (juce::Component& parent, const juce::String& title) -> Dropdown*
        {
            for (auto* child : parent.getChildren())
            {
                auto* d = dynamic_cast<Dropdown*> (child);
                if (d != nullptr && d->getTitle() == title) return d;
                if (auto* inside = find (*child, title)) return inside;
            }
            return nullptr;
        };
        const auto choice = [&] (const char* title) -> Dropdown& { auto* d = find (page, title); REQUIRE (d != nullptr); return *d; };
        const auto choose = [&] (const char* title, int id) { choice (title).onChange (id); };

        CHECK (choice ("Output").shownText() == "Speakers");
        CHECK (choice ("Input").shownText() == "System default");
        CHECK_FALSE (choice ("Output channels").isVisible());           // two are all it has

        choose ("Sample rate", 48000);
        choose ("Buffer size", 128);
        CHECK (devices.getCurrentAudioDevice()->getCurrentSampleRate() == 48000.0);
        CHECK (choice ("Buffer size").shownText() == "128 (2.7 ms)");

        choose ("Output", 2);
        CHECK (devices.getCurrentAudioDevice()->getName() == "Studio card");
        CHECK (choice ("Output channels").isVisible());
        choose ("Output channels", 2);
        CHECK (devices.getCurrentAudioDevice()->getActiveOutputChannels().toInteger() == 12);
        CHECK (choice ("Output channels").shownText() == "3 and 4");

        choose ("Input", 2);
        CHECK (devices.getAudioDeviceSetup().inputDeviceName == "Desk microphone");
        choose ("Input", 1);
        CHECK (devices.getAudioDeviceSetup().inputDeviceName.isEmpty());
    }
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}
