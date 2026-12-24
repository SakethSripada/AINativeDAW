#pragma once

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
        ui::BrowserView::State browser;
        ui.view.reset();
        ui::MainView::Host host;
        host.browser.emplace (ui::BrowserView::Host { sounds, player, browser, {}, {} });
        ui.view = std::make_unique<ui::MainView> (ui.session, ui.transport, std::move (host));

        auto& view = *ui.view;
        auto& workspace = view.state();
        view.setSize (1600, 1000);
        const auto path = "'" + loop.getFullPathName().toStdString() + "'";
        const auto made = ui.session.run ("a = track.add('Loops')\na.vol = -3\naudio.add(a, " + path + ", at=1)\naudio.add(a, " + path + ", at=3)\naudio.add(a, " + path + ", at=4)\n"
                                          "l = track.add('Take')\ndevice.add(l, 'sampler')\nt9.mute = on", {});
        if (! made) std::cerr << made.error().message << "\n";
        const int loops = made->bindings.at ("a").number, take = made->bindings.at ("l").number;

        view.song().viewState().folded.insert (8);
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
        while (juce::detail::dispatchNextMessageOnSystemQueue (true)) {}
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

    static void empty (const Save& save)
    {
        UiFixture ui { "track.add('Kick')" };
        ui.view->setSize (1280, 800);
        ui.view->editors().setOpen (false);
        ui.view->frameClock().tick (1.0);
        save (*ui.view, "empty", 1.0f);

        // A track without a pattern: the tools stay on show, dimmed.
        ui.view->editors().setOpen (true);
        ui.view->state().selectTrack (1);
        for (const auto editor : { ui::Editor::steps, ui::Editor::notes })
        {
            ui.view->editors().show (editor);
            ui.view->frameClock().tick (1.0);
            save (*ui.view, editor == ui::Editor::steps ? "empty-steps" : "empty-notes", 1.25f);
        }
    }
};
}
