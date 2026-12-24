#pragma once

#include "UiFixture.h"
#include "engine/Export.h"
#include "ui/audio/AudioView.h"
#include "ui/devices/DevicePicker.h"
#include "ui/devices/DevicesView.h"
#include "ui/shell/ExportPanel.h"
#include "ui/shell/CreditsPanel.h"
#include "ui/shell/SettingsPanel.h"

namespace daw::test
{
/** Pictures of what the small song doesn't show: the browser, chains of devices, the editor of an
    audio clip, and the pages for settings and export. */
struct PanelShots
{
    using Save = std::function<void (juce::Component&, const juce::String& name)>;

    juce::File loop;
    Save save;
    std::function<void()> runMessages;

    juce::File root = juce::File::createTempFile ("shots"), pack = root.getChildFile ("Night Drums");
    ui::BrowserView::State state;
    UiFixture ui;
    library::SoundLibrary sounds { root.getChildFile ("cache") };
    SoundPlayer player { ui.engine->getDeviceManager().deviceManager };

    PanelShots (juce::File sound, Save s, std::function<void()> messages) : loop (std::move (sound)), save (std::move (s)), runMessages (std::move (messages)) {}
    ~PanelShots()
    {
        ui.view.reset();
        root.deleteRecursively();
    }

    bool run (const std::string& script)
    {
        const auto done = ui.session.run (script, {});
        if (! done) std::cerr << done.error().message << "\n";
        return (bool) done;
    }

    bool saveAll()
    {
        const auto lost = root.getChildFile ("Lost.wav");
        for (auto* name : { "Kicks/kick_dusty_01.wav", "Kicks/kick_dusty_02.wav", "Snares/snare_tight.wav", "Loops/keys_loop_120_Fm.wav" })
        {
            pack.getChildFile (name).getParentDirectory().createDirectory();
            loop.copyFileTo (pack.getChildFile (name));
        }

        loop.copyFileTo (lost);
        if (! run ("a = track.add('Break')\naudio.add(a, '" + loop.getFullPathName().toStdString() + "', at=1)\naudio.add(a, '" + lost.getFullPathName().toStdString() + "', at=9)\n"
                   "b = track.add('Bass')\nd = device.add(b, 'drum')\ne = device.add(b, 'saturator')\nf = device.add(b, 'reverb')\ne.active = off")) return false;
        lost.deleteFile();
        sounds.setFolders ({ { pack } });
        sounds.waitUntilRead();
        state.openBranches.insert ("effects");

        ui::MainView::Host host;
        host.browser.emplace (ui::BrowserView::Host { sounds, player, state, {}, {} });
        ui.view = std::make_unique<ui::MainView> (ui.session, ui.transport, std::move (host));
        auto& view = *ui.view;
        auto& w = view.state();
        view.setVisible (true);
        view.setSize (1300, 900);

        w.selectTrack (2);
        w.selection.setDevice (1);
        view.views().open (ui::View::sound);
        view.views().open (ui::View::library);
        runMessages();
        view.library()->rows().updateContent();
        for (int device : { 1, 2 }) UiFixture::find<ui::DevicesView> (view)->panel (device)->refresh();
        save (view, "browser");

        view.library()->searchFor ("dusty");
        view.library()->rows().selectRow (3);
        for (int i = 0; i < 2; ++i) { save (*view.library(), "browser-search"); runMessages(); }

        auto& devices = *UiFixture::find<ui::DevicesView> (view);
        view.pick ({ .what = ui::PickerRequest::What::effect, .track = 2, .from = devices.localAreaToGlobal (juce::Rectangle<int> (500, 100, 34, 100)) });
        runMessages();
        save (view, "device-picker");
        if (auto* box = juce::ModalComponentManager::getInstance()->getModalComponent (0)) box->exitModalState();
        runMessages();

        w.selection.selectClip (w.scene.clipList().front().number, 1, 0);
        view.views().open (ui::View::notes);
        runMessages();

        // Files are read once something shows them.
        for (int i = 0; i < 2; ++i) { save (*view.layoutHost().groupOf (ui::View::notes), "audio"); runMessages(); }

        if (! run ("section.add('Verse', at=1)\nmeter.set(at=5, meter='3/4')\ntempo.set(at=3, bpm=96)\ntempo.set(at=5, bpm=140, over=2bar)\ntempo.set(at=9, bpm=90)\ntempo.set(at=10, bpm=66)\nmeter.set(at=10, meter='7/8')\ntempo.set(at=10.2, bpm=77)\nmeter.set(at=11, meter='4/4')")) return false;
        runMessages();
        save (view, "tempo");
        return savePages();
    }

    bool savePages()
    {
        ui::Settings settings;
        settings.exportFolders = { pack, root };
        for (const auto page : { ui::SettingsPanel::agents, ui::SettingsPanel::playback, ui::SettingsPanel::general })
        {
            ui::SettingsPanel::Host host;
            host.agents = [] { return std::vector<std::string> { "agent" }; };
            ui::SettingsPanel panel (settings, std::move (host), std::make_unique<juce::Component>());
            panel.showPage (page);
            save (panel, page == ui::SettingsPanel::agents ? "settings-agents" : page == ui::SettingsPanel::playback ? "settings-playback" : "settings-general");
        }

        ui::CreditsPanel credits;
        save (credits, "credits");

        Exporter exporter;
        ExportOptions options;
        options.file = root.getChildFile ("Song.wav");
        ui::ExportPanel panel (exporter, {}, options, ui::ExportPanel::rangesIn (ui.view->state(), {}), 0);
        panel.setSize (ui::ExportPanel::idealWidth, panel.idealHeight());
        save (panel, "export");
        return true;
    }
};
}
