#include "UiFixture.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;

namespace
{
constexpr Ticks beat = notation::ticksPerBeat;

struct Beginner : test::UiFixture
{
    Beginner() : UiFixture (R"(d = track.add('Drums')
k = track.add('Keys')
a = pattern.add(d, len=1bar)
clip.place(a, at=1)
b = pattern.add(k, len=1bar)
clip.place(b, at=1))")
    {
        INFO (problem);
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        view->state().selectTrack (1);
    }

    void fill (int track)   { setNotes (view->state(), track, "Add", { { track, { { 0, 60, beat, 100, false } } } }); frame(); }
    void empty (int track)  { setNotes (view->state(), track, "Clear", { { track, {} } }); frame(); }
};
}

TEST_CASE_METHOD (Beginner, "a click changes what the hint bar says of the same place", "[ui][hints]")
{
    view->views().open (View::steps);
    HintBar& bar = *find<HintBar> (*view);
    auto& rows = dynamic_cast<StepsView&> (*view->views().pane (View::steps)).rows();
    const juce::Point<int> cell (StepsCanvas::headerWidth + 28, 15);
    REQUIRE (rows.hintAt (cell, {}).actions.front().verb == "Add");
    const auto place = view->getLocalPoint (&rows, cell);
    view->setVisible (true);
    REQUIRE (view->getComponentAt (place) == &rows);

    const auto isSame = [&] (const juce::Image& a, const juce::Image& b)
    {
        for (int x = 0; x < a.getWidth(); ++x)
            for (int y = 0; y < a.getHeight(); ++y) if (a.getPixelAt (x, y) != b.getPixelAt (x, y)) return false;
        return true;
    };
    const auto picture = [&] { return bar.createComponentSnapshot (bar.getLocalBounds().withWidth (600), true, 1.0f); };
    bar.lookAt (place, {});
    const auto before = picture();
    click (rows, cell);
    REQUIRE (rows.hintAt (cell, {}).actions.front().verb == "Clear");
    const auto after = picture();
    CHECK_FALSE (isSame (before, after));
    bar.lookAt (place, {});
    CHECK (isSame (after, picture()));
}

TEST_CASE_METHOD (Beginner, "the hint bar follows a drag to its end, and then speaks of what is under the pointer", "[ui][hints]")
{
    struct Source final : juce::Component, HintSource
    {
        juce::String text;
        Hint hintAt (juce::Point<int>, juce::ModifierKeys) override     { return { text, {} }; }
    } source;

    HintBar bar (source);
    source.setSize (200, 100);
    source.setVisible (true);
    source.text = "Bar 2";
    bar.follow (event (source, { 50, 50 }, { 10, 50 }));
    CHECK (bar.shown().subject == "Bar 2");
    source.text = "Bar 3";                              // the canvas has followed the pointer
    bar.frame();
    CHECK (bar.shown().subject == "Bar 3");
    source.text = "A clip";
    bar.release (event (source, { 50, 50 }, { 10, 50 }));
    CHECK (bar.shown().subject == "A clip");
    source.text = "Something else";
    bar.frame();
    CHECK (bar.shown().subject == "A clip");
}

TEST_CASE_METHOD (Beginner, "a new song begins with its steps, unless the editors are folded away", "[ui][layout]")
{
    view->views().open (View::mixer);
    view->beginNew();
    CHECK (view->views().isInFront (View::steps));
    view->views().open (View::mixer);
    view->views().fold (View::mixer);
    view->beginNew();
    CHECK_FALSE (view->views().isInFront (View::steps));
}

TEST_CASE_METHOD (Beginner, "the hint bar forgets what the pointer has left", "[ui][hints]")
{
    HintBar& bar = *find<HintBar> (*view);
    const auto picture = [&] { return bar.createComponentSnapshot (bar.getLocalBounds().withWidth (600), true, 1.0f); };
    const auto isBlank = [&]
    {
        const auto image = picture();
        for (int x = 0; x < image.getWidth(); ++x)
            for (int y = 0; y < image.getHeight(); ++y) if (image.getPixelAt (x, y) != color::ground) return false;
        return true;
    };

    view->setVisible (true);
    bar.lookAt (view->song().getBounds().getCentre(), {});
    CHECK_FALSE (isBlank());
    bar.lookAt ({ -5, 300 }, {});
    CHECK (isBlank());
}

//==============================================================================
TEST_CASE ("a track row says why it is silent and a click cures it", "[ui][silence]")
{
    test::UiFixture window { "b = track.add('Bass'); device.add(b, 'wavetable'); clip.add(b, at=1, len=1bar, notes='C2@1')\n"
                             "k = track.add('Keys'); device.add(k, 'wavetable'); clip.add(k, at=1, len=1bar, notes='C4@1')\nb.solo = on" };
    INFO (window.problem);
    REQUIRE (window.problem.empty());
    window.view->setSize (1600, 1000);
    auto& song = window.view->song();
    auto& scene = window.view->state().scene;
    CHECK (scene.silenceText (2) == "Bass is soloed");
    CHECK (scene.silenceText (1).isEmpty());

    song.viewState().heights[2] = 70;
    song.refresh();
    auto& list = *test::UiFixture::find<TrackList> (song);
    const auto* row = song.timeline().layout.rowOf (2);
    const juce::Point<int> reason (60, row->y - song.viewState().top() + 52);
    CHECK (list.hintAt (reason, {}).subject == "Keys: Bass is soloed");
    test::UiFixture::click (list, reason);
    CHECK_FALSE (scene.track (1)->solo);
    CHECK (scene.silenceText (2).isEmpty());
}
