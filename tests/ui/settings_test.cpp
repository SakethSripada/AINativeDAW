#include "UiFixture.h"
#include "app/SettingsStore.h"
#include "sampled/TestSounds.h"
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

        panel.showPage (SettingsPanel::playback);
        auto* stopping = find (panel, "When stopped");
        REQUIRE (stopping != nullptr);
        test::UiFixture::click (*stopping, { stopping->getWidth() - 10, 10 });
        CHECK (reported.back().staysWhereStopped);
    }

    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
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
