#include "model/MusicalKey.h"
#include "ui/support/NoteEdits.h"
#include "ui/support/Selection.h"
#include "ui/support/Snap.h"
#include "ui/steps/StepLayout.h"
#include "ui/notes/NotesState.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace daw;
using namespace daw::ui;
using Catch::Matchers::WithinAbs;

namespace
{
constexpr Ticks beat = daw::notation::ticksPerBeat, bar = 4 * beat;

struct Counter final : Selection::Listener
{
    explicit Counter (Selection& s) : selection (s)     { selection.addListener (this); }
    ~Counter() override                                 { selection.removeListener (this); }
    void selectionChanged() override                    { ++count; }
    Selection& selection;
    int count = 0;
};
}

TEST_CASE ("time and pixels map both ways", "[ui][axis]")
{
    TimeAxis axis { 240.0, 1000.0 };
    CHECK_THAT (axis.toX (1000), WithinAbs (0.0, 1e-9));
    CHECK_THAT (axis.toX (1240), WithinAbs (1.0, 1e-9));
    for (double x : { -5.0, 0.0, 17.0, 1500.0 }) CHECK_THAT (axis.toX (axis.toTicks (x)), WithinAbs (x, 1e-9));
}

TEST_CASE ("zooming keeps the time under the pointer", "[ui][axis]")
{
    TimeAxis axis { 240.0, 50000.0 };
    const auto under = axis.toTicks (300);
    axis.zoomAround (300, 2.5, 4, 60000);
    CHECK (std::abs (axis.toTicks (300) - under) <= 1);
    CHECK_THAT (axis.ticksPerPixel, WithinAbs (96.0, 1e-9));

    // At the left edge and at the limits it stops instead of going past them.
    axis = { 240.0, 0.0 };
    axis.zoomAround (300, 0.1, 4, 1000);
    CHECK (axis.origin == 0.0);
    CHECK (axis.ticksPerPixel == 1000.0);
}

TEST_CASE ("snapping rounds to the grid", "[ui][snap]")
{
    CHECK (snap::nearest (beat + 100, beat) == beat);
    CHECK (snap::nearest (beat + beat / 2, beat) == 2 * beat);
    CHECK (snap::down (2 * beat - 1, beat) == beat);
    CHECK (snap::up (beat + 1, beat) == 2 * beat);
    CHECK (snap::up (beat, beat) == beat);
    CHECK (snap::nearest (-beat + 10, beat) == -beat);
    CHECK (snap::nearest (1234, 0) == 1234);
}

TEST_CASE ("grid lines never crowd", "[ui][snap]")
{
    for (double ticksPerPixel : { 4.0, 40.0, 400.0, 4000.0, 60000.0 })
    {
        const TimeAxis axis { ticksPerPixel, 0.0 };
        const auto step = visibleGrid (beat / 4, axis, bar);
        CHECK (axis.pixels (step) >= 7.0);
        CHECK ((step < bar || step % bar == 0));
    }
}

//==============================================================================
TEST_CASE ("clips and notes are never selected together", "[ui][selection]")
{
    Selection s;
    s.selectClip (3, 1, 2);
    CHECK (s.track() == 1);
    CHECK (s.pattern() == 2);
    s.setNotes ({ { 1, 1, 0, 60 } });
    CHECK (s.clips().empty());
    CHECK (s.hasNote ({ 1, 1, 0, 60 }));
    s.toggleClip (4, 1, 2);
    CHECK (s.notes().empty());
    s.toggleClip (3, 1, 2);
    CHECK (s.clips() == std::vector { 3, 4 });
    s.toggleClip (4, 1, 2);
    CHECK (s.clips() == std::vector { 3 });
}

TEST_CASE ("the selection reports only real changes", "[ui][selection]")
{
    Selection s;
    Counter counter { s };
    s.selectClip (3, 1, 2);
    s.selectClip (3, 1, 2);
    CHECK (counter.count == 1);
    s.clear();
    CHECK (counter.count == 2);
    CHECK (s.track() == 1);         // clearing keeps what the editors show
    s.clear();
    CHECK (counter.count == 2);
}

TEST_CASE ("the selection forgets what was deleted", "[ui][selection]")
{
    Selection s;
    s.setTrack (1);
    s.setPattern (7);
    s.setClips ({ 5, 3, 5 });
    s.prune (7, [] (int) { return false; }, [] (int c) { return c == 5; }, [] (int) { return true; });
    CHECK (s.track() == 0);
    CHECK (s.pattern() == 7);
    CHECK (s.clips() == std::vector { 5 });
}

//==============================================================================
TEST_CASE ("every pixel of a step belongs to it", "[ui][steps]")
{
    for (int width : { StepLayout::usualWidth, StepLayout::narrowWidth })
        for (Ticks step : { beat / 4, beat / 3, beat / 2, beat / 8 })
        {
            StepLayout layout { step, 4 * bar, bar, width };
            for (int i = 0; i < layout.count(); ++i)
            {
                CHECK (layout.indexAt (layout.xOf (i)) == i);
                CHECK (layout.indexAt (layout.xOf (i) + width - 1) == i);
                if (i > 0) CHECK (layout.xOf (i) - layout.xOf (i - 1) >= width + StepLayout::gap);
            }
            CHECK (layout.indexAt (0) == -1);
            CHECK (layout.indexAt (layout.totalWidth() + 5) == -1);
        }
}

TEST_CASE ("steps are grouped by the beats of their meter", "[ui][steps]")
{
    const auto groups = [] (daw::notation::Meter meter)
    {
        StepLayout layout { beat / 4, 2 * meter.bar(), meter.bar() };
        layout.beat = meter.beat();
        std::vector<int> sizes;
        for (int i = 0; i < layout.count(); ++i)
            if (const auto place = (std::size_t) layout.beatOf (i); place < sizes.size()) ++sizes[place]; else sizes.push_back (1);
        return sizes;
    };
    CHECK (groups ({ 4, 4 }) == std::vector { 4, 4, 4, 4, 4, 4, 4, 4 });
    CHECK (groups ({ 3, 4 }) == std::vector { 4, 4, 4, 4, 4, 4 });
    CHECK (groups ({ 6, 8 }) == std::vector { 6, 6, 6, 6 });
    CHECK (groups ({ 7, 8 }) == std::vector { 4, 4, 4, 2, 4, 4, 4, 2 });
}

TEST_CASE ("steps are wider apart at beats and bars", "[ui][steps]")
{
    const StepLayout layout { beat / 4, 2 * bar, bar };
    CHECK (layout.xOf (1) - layout.xOf (0) == 26);
    CHECK (layout.xOf (4) - layout.xOf (3) == 30);
    CHECK (layout.xOf (16) - layout.xOf (15) == 34);
}

TEST_CASE ("notes are read as steps and rolls", "[ui][steps]")
{
    constexpr Ticks step = beat / 4;
    auto notes = steps::with ({}, 2, step, 36, 100);
    notes = steps::with (notes, 5, step, 36, 50);
    notes = steps::withRepeats (notes, 5, step, 8);

    auto cells = steps::cells (notes, step, bar);
    REQUIRE (cells.size() == 16);
    CHECK (cells[2].count == 1);
    CHECK (cells[5].count == 8);
    CHECK (cells[5].velocity == 50);
    CHECK (cells[6].count == 0);

    notes = steps::withRepeats (notes, 5, step, 1);
    CHECK (steps::cells (notes, step, bar)[5].count == 1);
    CHECK (steps::without (notes, 5, step).size() == 1);

    // A little early is still the same step.
    notes[0].start -= 40;
    CHECK (steps::cells (notes, step, bar)[2].count == 1);
}

TEST_CASE ("repeats go round", "[ui][steps]")
{
    std::vector<int> seen;
    for (int n = 1; seen.empty() || n != 1; n = steps::nextRepeat (n)) seen.push_back (n);
    CHECK (seen == std::vector { 1, 2, 3, 4, 6, 8 });
}

TEST_CASE ("shifting steps wraps around the pattern", "[ui][steps]")
{
    const auto notes = steps::filled (4, beat / 4, bar, 36, 100);
    REQUIRE (notes.size() == 4);
    const auto earlier = steps::rotated (notes, -beat / 4, bar);
    CHECK (earlier.back().start == bar - beat / 4);
    CHECK (steps::rotated (earlier, beat / 4, bar) == notes);
}

//==============================================================================
TEST_CASE ("notes keep their shape when they reach an edge", "[ui][notes]")
{
    NoteList chosen { { 0, 60, beat }, { beat, 64, beat }, { 2 * beat, 126, beat } };
    auto moved = chosen;
    CHECK (edits::move (moved, -beat, 5, bar, beat / 4) == 0);
    CHECK (moved[0].start == 0);
    CHECK (moved[1].start == beat);
    CHECK (moved[2].pitch == 127);
    CHECK (moved[1].pitch - moved[0].pitch == 4);

    moved = chosen;
    CHECK (edits::move (moved, 100 * bar, 0, bar, beat / 4) == 2 * beat - beat / 4);
    CHECK (moved[2].start == bar - beat / 4);           // the last step, where it still sounds
    CHECK (moved[2].start - moved[0].start == 2 * beat);

    // One that is behind the last step already stays there when only its pitch changes.
    NoteList late { { bar - 1, 60, beat } };
    CHECK (edits::move (late, 0, 1, bar, beat / 4) == 0);
    CHECK (late[0].start == bar - 1);
}

TEST_CASE ("a note dropped on another replaces it", "[ui][notes]")
{
    const NoteList notes { { 0, 60, beat, 50 }, { beat, 60, beat, 90 } };
    const std::vector<NoteKey> key { { 1, 1, beat, 60 } };
    auto parts = edits::take (notes, key);
    edits::move (parts.chosen, -beat, 0, bar, beat / 4);
    const auto joined = edits::join (std::move (parts));
    REQUIRE (joined.size() == 1);
    CHECK (joined[0].velocity == 90);
}

TEST_CASE ("resizing leaves a playable note", "[ui][notes]")
{
    NoteList notes { { beat, 60, beat } };
    edits::resize (notes, -10 * beat, true, beat / 4, bar);
    CHECK (notes[0].length == beat / 4);
    notes = { { beat, 60, beat } };
    edits::resize (notes, 10 * beat, false, beat / 4, bar);
    CHECK (notes[0].start + notes[0].length == 2 * beat);
    CHECK (notes[0].length == beat / 4);
    notes = { { beat, 60, beat } };
    edits::resize (notes, 100 * bar, true, beat / 4, bar);
    CHECK (notes[0].start + notes[0].length == bar);
}

TEST_CASE ("quantizing stays inside the pattern", "[ui][notes]")
{
    NoteList notes { { 100, 60, beat }, { bar - 10, 60, beat } };
    edits::quantize (notes, beat / 4, bar);
    CHECK (notes[0].start == 0);
    CHECK (notes[1].start == bar - beat / 4);
}

//==============================================================================
TEST_CASE ("keys are read and written", "[ui][key]")
{
    const auto fMinor = MusicalKey::parse ("Fm");
    REQUIRE (fMinor);
    for (int pitch : { 53, 55, 56, 58, 60, 61, 63 }) CHECK (fMinor->contains (pitch));
    for (int pitch : { 54, 57, 59, 62, 64 }) CHECK_FALSE (fMinor->contains (pitch));
    CHECK (pitchName (56, fMinor) == juce::String (juce::CharPointer_UTF8 ("A\xe2\x99\xad" "3")));
    CHECK (pitchName (56, MusicalKey::parse ("E")) == juce::String (juce::CharPointer_UTF8 ("G\xe2\x99\xaf" "3")));
    CHECK (MusicalKey { 10, true }.toText() == "Bbm");
    CHECK (MusicalKey { 10, true }.shortName() == juce::String (juce::CharPointer_UTF8 ("B\xe2\x99\xad" "m")));
    CHECK_FALSE (MusicalKey::parse (""));
    CHECK_FALSE (MusicalKey::parse ("H"));

    for (auto& k : allKeys())
    {
        const auto again = MusicalKey::parse (k.toText());
        REQUIRE (again);
        CHECK (again->root == k.root);
        CHECK (again->isMinor == k.isMinor);
    }
}

TEST_CASE ("pitch rows map to pixels, folded or not", "[ui][notes]")
{
    PitchRows rows;
    CHECK (rows.pitches().size() == 128);
    for (int pitch = 0; pitch < 128; ++pitch) CHECK (rows.pitchAt (rows.yOf (pitch) + rows.height - 1) == pitch);

    rows.rebuild (MusicalKey::parse ("Fm"), std::bitset<128>().set (57));
    CHECK (rows.isShown (57));                      // outside the key, but in use
    CHECK_FALSE (rows.isShown (59));
    CHECK (rows.above (60, 1) == 61);
    CHECK (rows.above (61, 1) == 63);
    CHECK (rows.pitchAt (rows.yOf (60)) == 60);

    // A chord goes up by rows, and stops as one at the top.
    NoteList chord { { 0, 60 }, { 0, 63 }, { 0, 125 } };
    rows.raise (chord, 1);
    CHECK (chord[0].pitch == 61);
    CHECK (chord[1].pitch == 65);
    CHECK (chord[2].pitch == 127);
    rows.raise (chord, 5);
    CHECK (chord[0].pitch == 61);
}
