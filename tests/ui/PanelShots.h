#pragma once

#include "UiFixture.h"
#include "engine/Export.h"
#include "ui/audio/AudioView.h"
#include "ui/devices/DevicesView.h"
#include "ui/library/Picker.h"
#include "ui/shell/ExportPanel.h"
#include "ui/shell/CreditsPanel.h"
#include "ui/shell/SettingsPanel.h"
#include "ui/shell/ShortcutsPanel.h"

namespace daw::test
{
/** Pictures of what the small song doesn't show: the library, choosing sounds, chains of devices, the editor of an
    audio clip, and the pages for settings and export. */
struct PanelShots
{
    using Save = std::function<void (juce::Component&, const juce::String& name)>;

    juce::File loop;
    Save save;
    std::function<void()> runMessages;

    juce::File root = juce::File::createTempFile ("shots"), pack = root.getChildFile ("Night Drums");
    ui::LibraryView::State state;
    UiFixture ui;
    library::SoundLibrary sounds { root.getChildFile ("cache") };
    library::KeptSounds kept;
    ui::MadePhrases phrases;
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
        state.openBranches.insert ("drums/kick");
        for (auto* id : { "wavetable/Glass Bell", "drum/Clean Kick" }) kept.setFavorite (id, true);

        ui::MainView::Host host;
        host.browser.emplace (ui::LibraryView::Host { sounds, kept, player, phrases, state, {}, {} });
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
        for (int device : { 1, 2 }) UiFixture::find<ui::DevicesView> (view)->panel (device)->refresh();
        save (view, "library");

        auto& library = *view.library();
        for (auto [page, name] : { std::pair (ui::SoundRows::Page::samples, "library-samples"), std::pair (ui::SoundRows::Page::effects, "library-effects"), std::pair (ui::SoundRows::Page::project, "library-project") })
        {
            library.show (page);
            runMessages();
            save (library, name);
        }

        library.show (ui::SoundRows::Page::sounds);
        library.searchFor ("dusty");
        library.sounds().chooseFirst();
        for (int i = 0; i < 2; ++i) { save (library, "library-search"); runMessages(); }
        library.show (ui::SoundRows::Page::samples);
        library.sounds().chooseFirst();
        for (int i = 0; i < 2; ++i) { save (library, "library-file"); runMessages(); }
        player.stop();
        library.searchFor ({});
        saveDrag();
        savePickers();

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

    /** What is said while something is dragged over the names of the tracks and over the timeline. */
    void saveDrag()
    {
        auto& view = *ui.view;
        auto& lanes = view.song().timeline();
        const auto bell = ui::LibraryItem::of (*library::Catalog::get().find ("wavetable/Glass Bell"));
        auto sample = ui::LibraryItem::of (pack.getChildFile ("Loops/keys_loop_120_Fm.wav"));
        for (auto [item, y, name] : { std::tuple (bell, lanes.newTrackStrip().getCentreY(), "drag-new"), std::tuple (sample, 20, "drag-clip"), std::tuple (bell, 20, "drag-refused") })
        {
            const juce::var dragged (new ui::DraggedItems ({ item }));
            const juce::DragAndDropTarget::SourceDetails details (dragged, view.library(), view.getLocalPoint (&lanes, juce::Point<int> (240, y)));
            view.itemDragMove (details);
            save (view, name);
            view.itemDragExit (details);
        }
    }

    void savePickers()
    {
        using What = ui::PickerRequest::What;
        auto& view = *ui.view;
        const auto before = view.getLocalBounds();
        for (auto [width, height] : { std::pair (1100, 700), std::pair (1440, 900), std::pair (1920, 1080) })
        {
            view.setSize (width, height);
            view.perform (ui::Action::addTrack);
            runMessages();
            save (view, "picker-" + juce::String (width));
            view.picker()->close();
            runMessages();
        }

        view.setSize (1440, 900);
        const auto shot = [&] (const ui::PickerRequest& request, const char* name, const std::function<void (ui::Picker&)>& arrange)
        {
            view.pick (request);
            arrange (*view.picker());
            runMessages();
            save (view, name);
            view.picker()->close();
            runMessages();
        };

        shot ({ .what = What::sound }, "picker-search", [] (auto& p) { p.searchField().setText ("dark pad"); p.sounds().chooseFirst(); });
        shot ({ .what = What::sound }, "picker-keys", [] (auto& p) { p.kinds().choose ("keys"); });
        shot ({ .what = What::sound }, "picker-files", [] (auto& p) { p.kinds().choose ("files"); });
        shot ({ .what = What::changeSound, .track = 2 }, "picker-change", [] (auto&) {});
        shot ({ .what = What::effect, .track = 2, .afterDevice = 2 }, "picker-effect", [] (auto&) {});
        shot ({ .what = What::changeSound, .track = 2, .afterDevice = 3 }, "picker-presets", [] (auto&) {});
        shot ({ .what = What::sound }, "picker-input", [] (auto& p) { p.kinds().choose ("record"); p.inputs().show ({ { "a", "Microphone" }, { "b", "Line 1 and 2" } }); p.inputs().setLevel (0, 0.3f); p.inputs().choose (0); });
        view.setSize (before.getWidth(), before.getHeight());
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

        ui::ShortcutsPanel shortcuts;
        save (shortcuts, "shortcuts");
        shortcuts.searchFor ("loop");
        save (shortcuts, "shortcuts-search");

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
