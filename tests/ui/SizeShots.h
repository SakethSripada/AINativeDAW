#pragma once

#include "DemoSong.h"
#include "UiFixture.h"
#include "library/KeptSounds.h"
#include "library/SoundLibrary.h"

namespace daw::test
{
/** The whole window with each of its views, at the three sizes that every view is checked at. */
struct SizeShots
{
    using Save = std::function<void (juce::Component&, const juce::String& name, float scale)>;

    static void saveAll (const Save& save)
    {
        UiFixture ui { demoSong };
        const auto cache = juce::File::createTempFile ("sounds");
        library::SoundLibrary sounds { cache };
        SoundPlayer player { ui.engine->getDeviceManager().deviceManager };
        library::KeptSounds kept;
        ui::MadePhrases phrases;
        ui::LibraryState state;
        ui.view.reset();
        ui::MainView::Host host;
        host.browser.emplace (ui::LibraryHost { sounds, kept, player, phrases, state, {}, {} });
        ui.view = std::make_unique<ui::MainView> (ui.session, ui.transport, std::move (host));
        const auto made = ui.session.run ("song.key = 'C# minor'\ndevice.add(t9, 'eq')\ndevice.add(t9, 'compressor')\ndevice.add(t9, 'reverb')", {});
        if (! made) std::cerr << made.error().message << "\n";

        auto& view = *ui.view;
        for (const auto size : { juce::Point<int> (1100, 700), juce::Point<int> (1440, 900), juce::Point<int> (1920, 1080) })
        {
            view.setSize (size.x, size.y);
            view.views().reset();                   // the usual layout for this size
            const auto name = juce::String (size.x) + "x" + juce::String (size.y) + "-";
            const auto both = [&] (const char* what)
            {
                view.frameClock().tick (1.0);
                save (view, name + what, 1.0f);
                save (view, name + what + "-200", 2.0f);
            };

            view.state().selectTrack (9);
            for (const auto& [editor, what] : { std::pair (ui::View::steps, "steps"), std::pair (ui::View::notes, "notes"), std::pair (ui::View::mixer, "mixer"), std::pair (ui::View::sound, "devices") })
            {
                view.views().open (editor);
                both (what);
            }

            view.views().open (ui::View::notes);
            view.perform (ui::Action::toggleBrowser);
            both ("browser");
            view.perform (ui::Action::toggleBrowser);
        }

        ui.view.reset();
        cache.deleteRecursively();
    }
};
}
