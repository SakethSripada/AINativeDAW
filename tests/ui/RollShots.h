#pragma once

#include "UiFixture.h"

namespace daw::test
{
/** Pictures of the piano roll: the frames of each movement one after the other on a sheet, and the whole window in
    the sizes that count. */
class RollShots
{
public:
    explicit RollShots (juce::File f) : folder (std::move (f)) {}

    void saveAll()
    {
        folder.createDirectory();
        ui::motion::isReduced = false;
        for (const auto& [width, height] : { std::pair (1100, 700), std::pair (1440, 900), std::pair (1920, 1080) }) window (width, height);
        movements();
    }

private:
    static constexpr int left = juce::ModifierKeys::leftButtonModifier, right = juce::ModifierKeys::rightButtonModifier;
    static constexpr const char* song = R"(a = track.add('Piano')
b = track.add('Bass')
song.key = 'Am'
p = pattern.add(a, len=4bar, notes='[A3 C4 E4]@1:2 A4@3:1 B4@4:1 | [A3 C4 F4]@1:2 C5@1:1.5 B4@3:.5 A4@3.5:1.5 | [G3 C4 E4]@1:2 E5@1:1.5 D5@3:1 C5@4:1 | [G3 B3 D4]@1:2 B4@1:3')
clip.place(p, at=1, len=8bar)
clip.add(b, at=1, len=8bar, notes='A2@1:2 | F2@1:2 | C2@1:2 | G2@1:2'))";

    juce::File folder;

    static void run (int frames)            { for (int i = 0; i < frames; ++i) UiFixture::frame(); }

    void save (const juce::Image& image, const juce::String& name) const
    {
        juce::FileOutputStream out (folder.getChildFile (name + ".png"));
        out.setPosition (0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream (image, out);
    }

    void window (int width, int height)
    {
        UiFixture f { song };
        ui::motion::isReduced = false;
        f.view->setVisible (true);
        f.view->setSize (width, height);
        f.view->state().selectTrack (1);
        f.view->views().open (ui::View::notes);
        run (60);
        auto& pane = dynamic_cast<ui::NotesView&> (*f.view->views().pane (ui::View::notes));
        const auto place = pane.grid().getLocalBounds().getCentre();
        pane.grid().mouseMove (UiFixture::event (pane.grid(), place, place, 0));
        run (10);
        save (f.view->createComponentSnapshot (f.view->getLocalBounds(), true, 1.0f), "roll-" + juce::String (width));
        std::cout << width << " x " << height << ": " << pane.grid().getHeight() / pane.viewState().rows.height << " rows\n";
        f.view->views().maximize (ui::View::notes, true);
        run (60);
        save (f.view->createComponentSnapshot (f.view->getLocalBounds(), true, 1.0f), "roll-" + juce::String (width) + "-maximized");
    }

    /** Runs an action and lays its frames on a sheet, from left to right and down. */
    void sheet (ui::NotesView& pane, juce::Rectangle<int> area, const juce::String& name, const std::function<void()>& act, int frames = 16)
    {
        constexpr int across = 4, gap = 4;
        constexpr float scale = 2.0f;
        const int width = juce::roundToInt (area.getWidth() * scale) + gap, height = juce::roundToInt (area.getHeight() * scale) + gap;
        juce::Image image (juce::Image::RGB, width * across, height * ((frames + across - 1) / across), true);
        juce::Graphics g (image);
        for (int i = 0; i < frames; ++i)
        {
            if (i == 1) act();
            if (i > 0) UiFixture::frame();
            g.drawImageAt (pane.createComponentSnapshot (area, true, scale), i % across * width, i / across * height);
        }
        save (image, name);
        run (60);
    }

    void movements()
    {
        using ui::Action;
        UiFixture f { song };
        ui::motion::isReduced = false;
        f.view->setVisible (true);
        f.view->setSize (1440, 900);
        f.view->state().selectTrack (1);
        f.view->views().open (ui::View::notes);
        f.view->state().hints.setLearned ("9 9 9 9 9");
        f.view->views().maximize (ui::View::notes, true);
        run (60);

        auto& pane = dynamic_cast<ui::NotesView&> (*f.view->views().pane (ui::View::notes));
        auto& grid = pane.grid();
        auto& state = pane.viewState();
        constexpr auto beat = notation::ticksPerBeat;
        const auto at = [&] (double beats, int pitch) { return juce::Point<int> (juce::roundToInt (state.axis.toX ((ui::Ticks) (beats * beat))), state.rows.yOf (pitch) - state.top() + state.rows.height / 2); };
        const auto around = [&] (double beats, int pitch, int width = 260, int height = 120) { return juce::Rectangle<int> (width, height).withCentre (grid.getPosition() + at (beats, pitch)); };
        const auto event = [&] (juce::Point<int> p, juce::Point<int> from, int mods) { return UiFixture::event (grid, p, from, mods); };

        sheet (pane, around (6, 69), "1-add", [&] { UiFixture::click (grid, at (6.1, 69)); });
        sheet (pane, around (6, 69), "2-delete", [&] { UiFixture::click (grid, at (6.1, 69), right); });

        const auto from = at (2.5, 69), to = at (3.5, 71);
        sheet (pane, around (3, 70), "3-move", [&] { grid.mouseDown (event (from, from, left)); grid.mouseDrag (event (to, from, left)); });
        sheet (pane, around (3, 70), "4-escape", [&] { grid.cancelDrag(); });

        const auto end = at (3, 69).translated (-3, 0);
        sheet (pane, around (3, 70), "5-resize", [&] { UiFixture::drag (grid, end, end.translated (60, 0)); });
        sheet (pane, around (3, 70), "6-undo", [&] { f.view->perform (Action::undo); });

        f.view->state().selection.setNotes (grid.notesIn (0, beat, 50, 70));
        sheet (pane, around (1, 62), "7-chord-by-keys", [&] { f.view->perform (Action::nudgeUp); });
        f.view->perform (Action::undo);
        run (60);

        f.view->perform (Action::sliceTool);
        grid.mouseMove (event (at (1, 60), at (1, 60), 0));
        sheet (pane, around (1, 62), "8-cut", [&] { UiFixture::drag (grid, at (0.7, 66), at (1.3, 55)); });
        f.view->perform (Action::undo);
        f.view->perform (Action::drawTool);
        run (60);

        sheet (pane, around (5.5, 74), "9-paint", [&] { UiFixture::drag (grid, at (4.6, 74), at (6.5, 74), left | juce::ModifierKeys::shiftModifier); });
        sheet (pane, around (17, 69, 500, 200), "10-extend", [&] { UiFixture::click (grid, at (17.1, 76)); });
        sheet (pane, pane.getLocalBounds().removeFromBottom (160).withWidth (420), "11-velocity", [&] { UiFixture::click (*UiFixture::find<ui::VelocityHeader> (pane), { 20, 10 }); });
    }
};
}
