#pragma once

#include "PendingMessages.h"
#include "DemoSong.h"
#include "UiFixture.h"

namespace daw::test
{
/** The window in states that the demo song at rest doesn't show: playing with levels, a clip
    under the pointer, recording, notices, the browser, a small window and an empty project. */
class ShellShots
{
public:
    using Save = std::function<void (juce::Component&, const juce::String& name, float scale)>;

    static void saveAll (const juce::File& loop, const Save& save)
    {
        busy (loop, save);
        takes (save);
        empty (save);
        docking (save);
    }

private:
    static te::HostedAudioDeviceInterface& soundCard (te::Engine& engine)
    {
        auto& devices = engine.getDeviceManager();
        devices.setCpuLimitBeforeMuting (1000.0);
        te::HostedAudioDeviceInterface::Parameters parameters;
        parameters.sampleRate = 44100;
        parameters.blockSize = 512;
        auto& card = devices.getHostedAudioDeviceInterface();
        card.initialise (parameters);
        card.prepareToPlay (44100, 512);
        devices.dispatchPendingUpdates();
        return card;
    }

    static void play (UiFixture& ui, te::HostedAudioDeviceInterface& card, double seconds)
    {
        for (int i = 0; i < seconds * 44100 / 512; ++i)
        {
            juce::AudioBuffer<float> audio (2, 512);
            juce::MidiBuffer midi;
            audio.clear();
            card.processBlock (audio, midi);
            if (i % 4 == 0) ui.view->frameClock().tick (i * 512 / 44100.0);
        }
    }

    static void busy (const juce::File& loop, const Save& save)
    {
        UiFixture ui { demoSong };
        const auto cache = juce::File::createTempFile ("sounds");
        library::SoundLibrary sounds { cache };
        SoundPlayer player { ui.engine->getDeviceManager().deviceManager };
        ui::LibraryView::State browser;
        library::KeptSounds kept;
        ui::MadePhrases phrases;
        ui.view.reset();
        ui::MainView::Host host;
        host.browser.emplace (ui::LibraryView::Host { sounds, kept, player, phrases, browser, {}, {} });
        ui.view = std::make_unique<ui::MainView> (ui.session, ui.transport, std::move (host));

        auto& view = *ui.view;
        auto& workspace = view.state();
        view.setSize (1600, 1000);
        const auto path = "'" + loop.getFullPathName().toStdString() + "'";
        const auto made = ui.session.run ("a = track.add('Loops')\na.vol = -3\naudio.add(a, " + path + ", at=1)\naudio.add(a, " + path + ", at=3)\naudio.add(a, " + path + ", at=4)\n"
                                          "l = track.add('Take')\ndevice.add(l, 'sampler')\nt9.mute = on", {});
        if (! made) std::cerr << made.error().message << "\n";
        const int loops = made->bindings.at ("a").number, take = made->bindings.at ("l").number;

        view.song().viewState().folded[8] = true;
        view.song().viewState().heights[10] = 24;
        view.song().viewState().heights[11] = 30;
        view.song().viewState().axis = { 200.0, 0.0 };
        view.song().refresh();
        workspace.selectTrack (loops);
        workspace.transport.setLoopRange ({ 0, 15360 * 2 });
        workspace.transport.setLooping (true);

        auto& card = soundCard (*ui.engine);
        workspace.transport.play();
        play (ui, card, 1.2);
        auto& canvas = view.song().timeline();
        const auto* row = canvas.layout.rowOf (loops);
        canvas.mouseMove (UiFixture::event (canvas, { 60, row->y + 20 }, { 60, row->y + 20 }, 0));
        save (view, "playing", 2.0f);
        juce::Thread::sleep (300);                          // painting asked for the waveforms
        handlePendingMessages();
        save (view, "playing", 2.0f);

        workspace.transport.stop();
        workspace.transport.setLooping (false);
        workspace.transport.setPosition (15360 * 3);
        workspace.selectTrack (take);
        view.perform (ui::Action::record);
        play (ui, card, 3.0);
        view.setSize (1280, 800);
        view.song().viewState().scrollY = 200;
        view.song().refresh();
        save (view, "recording", 1.25f);
        view.question().show ("Work from the last session was not saved: Night drive, 14:05", { { "Recover", [] {} }, { "Later", [] {} } });
        view.setSize (1100, 700);
        view.perform (ui::Action::toggleBrowser);
        save (view, "narrow", 1.5f);
        view.perform (ui::Action::record);
        ui.view.reset();
        cache.deleteRecursively();
    }

    /** A clip that a recording left with three takes. */
    static void takes (const Save& save)
    {
        UiFixture ui { "k = track.add('Keys'); clip.add(k, at=1, len=8bar, notes='C4@1:2 E4@2:2 G4@3:2'); pattern.add(k, len=4bar, notes='C3@1:4 E3@2:4'); pattern.add(k, len=4bar, notes='A3@1:4'); track.add('Bass')" };
        const auto made = ui.session.apply ("Takes", "user", [] (commands::Transaction& t) -> Status { daw::takes::setPatterns (t.project, clips::find (t.project, 1), { 1, 2, 3 }); t.changed ({ Kind::clip, 1 }, "take"); return Ok {}; });
        if (! made) std::cerr << made.error().message << "\n";
        ui.view->setSize (1280, 800);
        ui.view->frameClock().tick (1.0);
        save (*ui.view, "takes", 1.5f);
    }

    /** The usual layout at three sizes, and what moving views looks like. */
    static void docking (const Save& save)
    {
        using ui::View;
        UiFixture ui { demoSong };
        ui::Layouts kept;
        ui.view.reset();
        ui::MainView::Host host;
        host.proposals = &ui.proposals;
        host.layouts = &kept;
        ui.view = std::make_unique<ui::MainView> (ui.session, ui.transport, std::move (host));
        auto& view = *ui.view;
        auto& views = view.views();
        view.setVisible (true);
        view.state().selectTrack (1);
        const auto shot = [&] (const char* name) { view.frameClock().tick (1.0); save (view, name, 1.0f); };

        for (const auto [width, height] : { std::pair (1100, 700), std::pair (1440, 900), std::pair (1920, 1080) })
        {
            view.setSize (width, height);
            shot (("window-" + std::to_string (width)).c_str());
        }

        view.setSize (1440, 900);
        views.open (View::history);
        auto& tabs = view.layoutHost().groupOf (View::mixer)->tabs();
        const auto from = tabs.placeOf (3).getCentre();
        const auto to = [&] (juce::Point<int> p) { return tabs.getLocalPoint (&view.layoutHost(), p); };
        const auto song = view.layoutHost().groupOf (View::song)->getBounds();
        UiFixture::drag (tabs, from, to ({ song.getRight() - 60, 200 }), juce::ModifierKeys::leftButtonModifier, false);
        shot ("dock-beside");
        tabs.mouseDrag (UiFixture::event (tabs, to ({ view.layoutHost().getWidth() - 100, 14 }), from));
        shot ("dock-tab");
        tabs.mouseDrag (UiFixture::event (tabs, to ({ song.getRight() - 60, 200 }), from));
        tabs.mouseUp (UiFixture::event (tabs, {}, from));
        shot ("dock-dropped");
        views.fold (View::steps);
        views.fold (View::history);
        shot ("dock-folded");
        for (auto* name : { "Writing", "Mixing", "Sound design" })
        {
            views.choose (name);
            shot (("layout-" + juce::String (name).toLowerCase().replaceCharacter (' ', '-').toStdString()).c_str());
        }
    }

    static void empty (const Save& save)
    {
        UiFixture ui { "track.add('Kick')" };
        ui.view->setSize (1280, 800);
        ui.view->views().fold (ui::View::steps);
        ui.view->frameClock().tick (1.0);
        save (*ui.view, "empty", 1.0f);

        // A track without a pattern, and nothing selected, where the tools stay on show, dimmed.
        for (const int track : { 1, 0 })
        {
            ui.view->state().selectTrack (track);
            for (const auto editor : { ui::View::steps, ui::View::notes })
            {
                ui.view->views().open (editor);
                ui.view->frameClock().tick (1.0);
                save (*ui.view, (std::string (track == 0 ? "idle" : "empty") + (editor == ui::View::steps ? "-steps" : "-notes")).c_str(), 1.25f);
            }
        }
    }
};
}
