#pragma once

#include "PaintMarks.h"
#include "UiFixture.h"
#include "ui/support/NoteDrag.h"
#include <ctime>
#include <iostream>

namespace daw::test
{
/** Times what a hand does to the timelines, frame by frame at double resolution: the events and
    the frame first, then painting exactly what they marked. */
class TimelineBench
{
public:
    TimelineBench (UiFixture& f, juce::String words) : ui (f), only (std::move (words)), image (juce::Image::RGB, 2 * ui.view->getWidth(), 2 * ui.view->getHeight(), true, juce::SoftwareImageType())
    {
        ui::motion::isReduced = false;
    }

    void run()
    {
        std::cout << "\nby hand at 2x, milliseconds of processor time" << juce::String().paddedRight (' ', 14) << "step              paint             limit\n"
                  << juce::String().paddedRight (' ', 48) << "  median     95%    median     95%\n";
        song();
        notes();
    }

    /** The same movements over waves. */
    void recordings()
    {
        auto& song = ui.view->song();
        auto& canvas = song.timeline();
        canvas.clipPainter().waveforms.waitUntilLoaded();
        const auto zoomTo = [&] (double ticks) { song.viewState().axis = { ticks, 0.0 }; song.viewState().scrollY = 0; song.refresh(); };
        zoomTo (400.0);
        for (int i = 0; i < 10; ++i) { frame(); paint (ui.view->getLocalBounds()); canvas.clipPainter().waveforms.waitUntilLoaded(); }
        measure ("recordings: touchpad sideways", 100, 6.0, [&] (int i) { wheel (canvas, { 600, 200 }, i < 50 ? -0.05f : 0.05f, 0.0f, true); });
        measure ("recordings: zoom, a notch in 10 frames", 100, 8.0, [&] (int i) { if (i % 10 == 0) zoom (canvas, i < 50 ? 0.3f : -0.3f, false); });
        measure ("recordings: zoom on a touchpad", 100, 8.0, [&] (int i) { zoom (canvas, i < 50 ? 0.02f : -0.02f, true); });

        zoomTo (400.0);
        std::vector<int> clips;
        for (auto& c : ui.view->state().scene.clipList()) if (clips.size() < 50) clips.push_back (c.number);
        ui.view->state().selection.setClips (clips);
        drag ("recordings: 50 clips dragged", canvas, { 30, 40 }, { 6, 0 }, 60, 4.0);
    }

private:
    UiFixture& ui;
    const juce::String only;
    juce::Image image;
    double now = 1000.0;

    /** Of this thread, so that other programs on the machine don't count. */
    static double milliseconds()
    {
       #if JUCE_WINDOWS
        return juce::Time::getMillisecondCounterHiRes();
       #else
        timespec t {};
        clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t);
        return (double) t.tv_sec * 1000.0 + (double) t.tv_nsec / 1.0e6;
       #endif
    }

    void frame()                                { ui.view->frameClock().tick (now += 1.0 / 120.0); }

    /** As a window does it, which knows its parts in pixels of the screen. */
    void paint (const juce::RectangleList<int>& area)
    {
        juce::RectangleList<int> onScreen;
        for (auto& part : area) onScreen.addWithoutMerging (part * 2);
        juce::Graphics g (image);
        if (! g.reduceClipRegion (onScreen)) return;
        g.addTransform (juce::AffineTransform::scale (2.0f));
        ui.view->paintEntireComponent (g, true);
    }

    template <class Step>
    void measure (const char* name, int frames, double limit, Step&& step)
    {
        if (! juce::String (name).contains (only)) return;

        // Until what came before has settled, and once to fill what is kept.
        for (int i = 0; i < 120; ++i) frame();
        paint (ui.view->getLocalBounds());
        PaintMarks marks (*ui.view);
        std::vector<double> steps, paints;

        for (int i = 0; i < frames; ++i)
        {
            const double start = milliseconds();
            step (i);
            frame();
            const double middle = milliseconds();
            if (const auto area = marks.take(); ! area.isEmpty()) paint (area);
            steps.push_back (middle - start);
            paints.push_back (milliseconds() - middle);
        }

        const auto at = [] (std::vector<double>& v, double part) { std::sort (v.begin(), v.end()); return juce::String (v[(std::size_t) (part * (double) (v.size() - 1))], 2).paddedLeft (' ', 8); };
        std::cout << juce::String (name).paddedRight (' ', 48) << at (steps, 0.5) << at (steps, 0.95) << "  " << at (paints, 0.5) << at (paints, 0.95) << juce::String (limit, 1).paddedLeft (' ', 9) << "\n";
    }

    static void wheel (juce::Component& c, juce::Point<int> at, float dx, float dy, bool isSmooth, int mods = 0)
    {
        c.mouseWheelMove (UiFixture::event (c, at, at, mods), { dx, dy, false, isSmooth, false });
    }

    static void zoom (juce::Component& c, float by, bool isSmooth)      { wheel (c, { 600, 200 }, 0.0f, by, isSmooth, juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::commandModifier); }

    /** One long drag, a step of the pointer for each frame. */
    void drag (const char* name, juce::Component& c, juce::Point<int> from, juce::Point<int> step, int frames, double limit)
    {
        c.mouseDown (UiFixture::event (c, from, from));
        c.mouseDrag (UiFixture::event (c, from + step, from));
        measure (name, frames, limit, [&] (int i) { c.mouseDrag (UiFixture::event (c, from + step * (i < frames / 2 ? i : frames - i), from)); });
        ui.view->state().session.cancelGesture();
        c.mouseUp (UiFixture::event (c, from, from));
    }

    void song()
    {
        auto& view = *ui.view;
        auto& song = view.song();
        auto& canvas = song.timeline();
        auto& state = song.viewState();
        const auto zoomTo = [&] (double ticks) { state.axis = { ticks, 0.0 }; state.scrollY = 0; song.refresh(); };

        view.views().open (ui::View::steps);
        zoomTo (800.0);
        measure ("song: touchpad sideways", 100, 6.0, [&] (int i) { wheel (canvas, { 600, 200 }, i < 50 ? -0.05f : 0.05f, 0.0f, true); });
        measure ("song: touchpad down", 100, 6.0, [&] (int i) { wheel (canvas, { 600, 200 }, 0.0f, i < 50 ? -0.05f : 0.05f, true); });
        measure ("song: wheel, a notch in 10 frames", 100, 6.0, [&] (int i) { if (i % 10 == 0) wheel (canvas, { 600, 200 }, 0.0f, i < 50 ? -0.3f : 0.3f, false); });
        measure ("song: zoom, a notch in 10 frames", 100, 8.0, [&] (int i) { if (i % 10 == 0) zoom (canvas, i < 50 ? 0.3f : -0.3f, false); });
        measure ("song: zoom on a touchpad", 100, 8.0, [&] (int i) { zoom (canvas, i < 50 ? 0.02f : -0.02f, true); });
        measure ("song: hover over clips", 100, 2.0, [&] (int i) { canvas.mouseMove (UiFixture::event (canvas, { 20 + i * 7, 70 }, { 20 + i * 7, 70 }, 0)); });

        zoomTo (800.0);
        view.state().selection.clear();
        drag ("song: one of 5000 clips dragged", canvas, { 30, 70 }, { 6, 0 }, 100, 2.0);

        zoomTo (800.0);
        std::vector<int> clips;
        for (auto& c : view.state().scene.clipList()) if (clips.size() < 50) clips.push_back (c.number);
        view.state().selection.setClips (clips);
        drag ("song: 50 of 5000 clips dragged", canvas, { 30, 70 }, { 6, 0 }, 60, 4.0);
        zoomTo (800.0);
    }

    void notes()
    {
        auto& view = *ui.view;
        view.views().open (ui::View::notes);
        view.views().maximize (ui::View::notes, true);
        view.state().selectTrack (1);
        auto& pane = dynamic_cast<ui::NotesView&> (*view.views().pane (ui::View::notes));
        auto& grid = pane.grid();
        auto& state = pane.viewState();
        view.perform (ui::Action::zoomToFit);
        for (int i = 0; i < 60; ++i) frame();

        measure ("notes: touchpad down", 100, 6.0, [&] (int i) { wheel (grid, { 600, 200 }, 0.0f, i < 50 ? -0.02f : 0.02f, true); });
        measure ("notes: zoom, a notch in 10 frames", 100, 8.0, [&] (int i) { if (i % 10 == 0) wheel (grid, { 600, 200 }, 0.0f, i < 50 ? 0.3f : -0.3f, false, juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::commandModifier); });
        view.perform (ui::Action::zoomToFit);
        for (int i = 0; i < 60; ++i) frame();

        const auto list = grid.notes();
        std::vector<ui::NoteKey> keys;
        for (auto& n : list) if (keys.size() < 12) keys.push_back (ui::NoteKey { view.state().selection.pattern(), 1, n.start, n.pitch });
        view.state().selection.setNotes (keys);
        const auto& first = list.front();
        const juce::Point<int> from { juce::roundToInt (state.axis.toX (first.start + first.length / 2)), juce::roundToInt (state.rows.yOf (first.pitch) - state.scrollY + state.rows.height / 2) };
        measure ("notes: hover", 100, 2.0, [&] (int i) { grid.mouseMove (UiFixture::event (grid, { from.x + i * 9, from.y }, { from.x + i * 9, from.y }, 0)); });
        drag ("notes: 12 notes dragged", grid, from, { 5, 1 }, 100, 2.0);

        // What follows an action, from the action itself until all is still.
        juce::Thread::sleep (400);                      // right after scrolling, the right button does nothing
        auto free = from;
        while (grid.hitTest (free.toFloat())) free.y -= state.rows.height;
        const auto ends = from.translated (juce::roundToInt (state.axis.pixels (first.length) / 2.0) - 2, 0);
        measure ("notes: add and undo, each in 20 frames", 100, 2.0, [&] (int i) { if (i % 40 == 0) UiFixture::click (grid, free); else if (i % 20 == 0) view.perform (ui::Action::undo); });
        measure ("notes: delete and undo, each in 20 frames", 100, 2.0, [&] (int i) { if (i % 40 == 0) UiFixture::click (grid, from, juce::ModifierKeys::rightButtonModifier); else if (i % 20 == 0) view.perform (ui::Action::undo); });
        view.state().selection.setNotes (keys);
        drag ("notes: 12 notes resized", grid, ends, { 3, 0 }, 100, 2.0);
        measure ("at rest", 120, 0.0, [] (int) {});

        // A long recording: every step reads and compares the whole lane.
        view.state().setProperty ({ Kind::pattern, view.state().selection.pattern() }, "len", "300bar");
        for (const int count : { 2000, 8000 })
        {
            ui::NoteList many;
            for (int i = 0; i < count; ++i) many.push_back ({ .start = i / 8 * notation::ticksPerBeat / 4, .pitch = 40 + 3 * (i % 8), .length = notation::ticksPerBeat / 4 });
            ui::setNotes (view.state(), view.state().selection.pattern(), "Many", { { 1, many } });
            const auto place = [&] (int step, int pitch) { return juce::Point<int> (juce::roundToInt (state.axis.toX (step * notation::ticksPerBeat / 4 + notation::ticksPerBeat / 8)), juce::roundToInt (state.rows.yOf (pitch) - state.scrollY + state.rows.height / 2)); };
            const auto name = [&] (const char* what) { return "notes: " + juce::String (what) + " of " + juce::String (count); };
            view.state().selection.setNotes ({});
            drag (name ("one dragged").toRawUTF8(), grid, place (1, 61), { 5, 1 }, 60, 4.0);
            view.state().selection.setNotes (state.shown.keysOf (many));
            drag (name ("all dragged").toRawUTF8(), grid, place (1, 61), { 5, 1 }, 60, 4.0);
        }
        view.views().maximize (ui::View::notes, false);
    }
};
}
