#pragma once

#include "UiFixture.h"
#include <catch2/catch_test_macros.hpp>

namespace daw::test::song
{
using namespace daw::ui;

inline constexpr Ticks beat = notation::ticksPerBeat, bar = 4 * beat;

/** A group of two tracks with one pattern, and a track on its own. */
struct Song : UiFixture
{
    Song() : UiFixture (R"(a = track.add('Kick')
b = track.add('Hat')
g = track.group('Beat', [a, b])
l = track.add('Lead')
p = pattern.add(g, len=1bar, notes='Kick: 1 3')
clip.place(p, at=1, len=2bar)
clip.place(p, at=5, len=2bar)
clip.add(l, at=2, len=1bar, notes='C4@1:4'))")
    {
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        state().axis = { 96.0, 0.0 };       // a beat is 40 pixels
        state().grid = bar;
        state().folded[group] = false;      // as someone who works on its tracks has it
        view->song().refresh();
    }

    ArrangementState& state()               { return view->song().viewState(); }
    ArrangementCanvas& canvas()             { return view->song().timeline(); }
    const Scene& scene()                    { return view->state().scene; }
    ui::Selection& selection()              { return view->state().selection; }

    juce::Point<int> at (Ticks t, int track)
    {
        const auto* row = canvas().layout.rowOf (track);
        REQUIRE (row != nullptr);
        return { juce::roundToInt (state().axis.toX (t)), row->y + row->height / 2 - state().top() };
    }

    static constexpr int alt = juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier;
    static constexpr int shift = juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier;
    static constexpr int ctrl = juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::commandModifier;
    static constexpr int kick = 1, hat = 2, group = 3, lead = 4;
};
}
