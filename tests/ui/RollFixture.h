#pragma once

#include "UiFixture.h"
#include <catch2/catch_test_macros.hpp>

namespace daw::test
{
inline constexpr ui::Ticks beat = notation::ticksPerBeat, bar = 4 * beat;
inline constexpr int left = juce::ModifierKeys::leftButtonModifier, shift = left | juce::ModifierKeys::shiftModifier, alt = left | juce::ModifierKeys::altModifier,
              right = juce::ModifierKeys::rightButtonModifier;

/** The piano roll on a passage of two bars that fills a clip of eight, a bass beside it, and later a clip on the first track. */
struct Roll : UiFixture
{
    explicit Roll (const std::string& script = R"(a = track.add('Keys')
b = track.add('Bass')
p = pattern.add(a, len=2bar, notes='C4@1:1 E4@2:1 G4@3:1 | -')
clip.place(p, at=1, len=8bar)
clip.add(b, at=1, len=2bar, notes='C2@1:4'))") : UiFixture (script)
    {
        INFO (problem);
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        view->state().selectTrack (1);
        view->views().open (ui::View::notes);
        view->views().maximize (ui::View::notes, true);
        state().axis = { 96.0, 0.0 };       // a beat is 40 pixels
        state().grid = beat / 4;
    }

    ui::NotesView& pane()                   { return dynamic_cast<ui::NotesView&> (*view->views().pane (ui::View::notes)); }
    ui::NotesState& state()                 { return pane().viewState(); }
    ui::NotesCanvas& grid()                 { return pane().grid(); }
    const ui::NoteList& notes()             { return grid().notes(); }
    const ui::PatternItem& pattern()        { return *view->state().scene.pattern (1); }
    ui::Selection& selection()              { return view->state().selection; }
    juce::Point<int> at (ui::Ticks t, int pitch)    { return { juce::roundToInt (state().axis.toX (t)), state().rows.yOf (pitch) - state().top() + state().rows.height / 2 }; }
    void hover (juce::Point<int> p, int mods = 0)       { grid().mouseMove (event (grid(), p, p, mods)); }

    void press (juce::Point<int> p, int clicks = 1)
    {
        grid().mouseDown (event (grid(), p, p, left, clicks));
        grid().mouseUp (event (grid(), p, p, left, clicks));
        if (clicks == 2) grid().mouseDoubleClick (event (grid(), p, p, left, clicks));
    }
};
}
