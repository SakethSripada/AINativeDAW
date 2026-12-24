#pragma once

#include "UiFixture.h"

namespace daw::test
{
/** What stands there right after something was added, before the first note: the new clip in the song and in
    the editor for it, and the question for a sound. */
class OpenShots
{
public:
    using Save = std::function<void (juce::Component&, const juce::String& name, float scale)>;

    static void saveAll (const Save& save)
    {
        add ("sound.add('Glass Bell', after=t1)", "open-melody", save);
        add ("sound.add('Clean Kick', after=t1)", "open-drums", save);
        add ("track.add('Track 3', after=t1)", "open-empty", save);
        ask (save);
    }

private:
    static constexpr const char* song = "k = track.add('Keys'); device.add(k, 'wavetable'); clip.add(k, at=1, len=8bar, loop=1bar, notes='C4@1 E4@2 G4@3')\n"
                                        "track.add('Voice')";

    static void show (UiFixture& ui)
    {
        ui.view->setVisible (true);
        ui.view->setSize (1600, 1000);
        ui.view->song().viewState().axis = { 200.0, 0.0 };
        ui.view->song().refresh();
    }

    static void add (const juce::String& script, const juce::String& name, const Save& save)
    {
        UiFixture ui { song };
        show (ui);
        auto& w = ui.view->state();
        if (const auto done = w.run ("Add", script)) w.openAdded (done->changes);
        for (int i = 0; i < 30; ++i) UiFixture::frame();
        save (*ui.view, name, 1.0f);
    }

    static void ask (const Save& save)
    {
        UiFixture ui { song };
        show (ui);
        ui.view->perform (ui::Action::addTrack);
        save (*ui.view, "open-ask", 1.0f);
    }
};
}
