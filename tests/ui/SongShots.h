#pragma once

#include "DemoSong.h"
#include "UiFixture.h"

namespace daw::test
{
/** Pictures of the song view while something is done in it, at three sizes of the window. */
class SongShots
{
public:
    using Save = std::function<void (juce::Component&, const juce::String& name)>;

    explicit SongShots (Save s) : save (std::move (s)) {}

    void saveAll()
    {
        for (const auto size : { juce::Point<int> (1100, 700), { 1440, 900 }, { 1920, 1080 } }) saveAt (size);
    }

private:
    using Action = ui::Action;
    static constexpr notation::Ticks bar = 4 * notation::ticksPerBeat;
    static constexpr int left = juce::ModifierKeys::leftButtonModifier, shift = juce::ModifierKeys::shiftModifier;
    Save save;

    void saveAt (juce::Point<int> size)
    {
        UiFixture ui { demoSong };
        auto& view = *ui.view;
        auto& song = view.song();
        auto& canvas = song.timeline();
        auto& state = song.viewState();
        view.setSize (size.x, size.y);
        state.axis = { 200.0, 4.0 * bar };
        song.refresh();

        const auto at = [&] (int track, double bars, int down = 24) { return juce::Point<int> (state.axis.pixelAt ((notation::Ticks) (bars * bar)), canvas.layout.rowShowing (track)->y - state.top() + down); };
        const auto hover = [&] (juce::Point<int> p, int mods = 0) { canvas.mouseMove (UiFixture::event (canvas, p, p, mods)); };
        const auto shot = [&] (const char* name) { save (view, juce::String (size.x) + "-" + name); };
        const auto run = [&] (const char* script) { if (const auto done = ui.session.run (script, {}); ! done) std::cerr << done.error().message << "\n"; };

        state.folded[8] = true;
        song.refresh();
        view.perform (Action::sliceTool);
        hover (at (9, 10.3));
        shot ("blade");
        hover (at (9, 10.3), shift);
        shot ("blade-all");

        view.perform (Action::drawTool);
        view.state().selection.selectClip (view.state().scene.clipList().front().number, 9, 0);
        view.state().selection.clear();
        hover (at (10, 5.4));
        shot ("draw-new");
        for (auto& c : view.state().scene.clipList()) if (c.owner == 10) { view.state().selection.selectClip (c.number, c.owner, c.pattern); break; }
        hover (at (10, 5.4));
        shot ("draw-linked");
        canvas.mouseExit (UiFixture::event (canvas, {}, {}, 0));
        view.perform (Action::pointerTool);

        // The first change of a clip that is linked.
        const int pattern = view.state().selection.pattern();
        auto notes = view.state().scene.pattern (pattern)->notes;
        notes.begin()->second.pop_back();
        ui::setNotes (view.state(), pattern, "Delete note", notes);
        for (int i = 0; i < 30; ++i) UiFixture::frame();         // it fades in
        shot ("linked");
        canvas.linkOffer().dismiss();

        run ("clip.copy(c1, to=7); clip.add(t11, at=7, len=5bar, notes='C4@1:8'); clip.add(t1, at=6, len=2bar, notes='1 3'); clip.add(t4, at=7, len=4bar, notes='1..4.5/.5')");
        shot ("overlaps");
        run ("t9.solo = on; t10.mute = on");
        shot ("solo");
        run ("track.unsolo(); t10.mute = off");

        auto& list = song.trackList();
        const auto row = [&] (int track) { return juce::Point<int> (70, canvas.layout.rowOf (track)->y - state.top() + 12); };
        ui::motion::isReduced = false;
        UiFixture::drag (list, row (9), row (11).translated (4, 20), left, false);
        for (int i = 0; i < 3; ++i) UiFixture::frame();
        shot ("moving-row");
        song.stepBack();
        ui::motion::isReduced = true;
        for (int i = 0; i < 3; ++i) UiFixture::frame();

        run ("automation.set(t11.vol, '1=-24dB 5=-6dB~.5 9=-6dB_ 10=-18dB'); automation.set(t11.pan, '1=-40 9=40')");
        view.state().selectTrack (11);
        view.perform (Action::showAutomation);
        view.perform (Action::writeAutomation);
        shot ("automation");
        view.perform (Action::writeAutomation);
        view.perform (Action::showAutomation);

        state.folded.clear();
        song.refresh();
        view.perform (ui::Action::toggleDock);
        shot ("open");
        song.sectionStrip().rename (view.state().scene.sectionList()[1].number);
        shot ("naming");
    }
};
}
