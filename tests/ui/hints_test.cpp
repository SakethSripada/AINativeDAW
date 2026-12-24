#include "UiFixture.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using Topic = Hints::Topic;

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

    Hints& hints()          { return view->state().hints; }
    void fill (int track)   { setNotes (view->state(), track, "Add", { { track, { { 0, 60, beat, 100, false } } } }); frame(); }
    void empty (int track)  { setNotes (view->state(), track, "Clear", { { track, {} } }); frame(); }
};
}

TEST_CASE_METHOD (Beginner, "a hint goes when its action is done and stays away after the second time", "[ui][hints]")
{
    view->editors().show (Editor::steps);
    frame();
    CHECK (hints().shows (Topic::placeHits));
    fill (1);
    CHECK_FALSE (hints().shows (Topic::placeHits));
    CHECK (hints().shows (Topic::spacePlays));      // one at a time, now this

    empty (1);
    CHECK (hints().shows (Topic::placeHits));
    fill (1);
    empty (1);
    CHECK_FALSE (hints().shows (Topic::placeHits));

    view->perform (Action::showHints);
    CHECK (hints().shows (Topic::placeHits));
}

TEST_CASE_METHOD (Beginner, "each editor has its own hint, and none is left over", "[ui][hints]")
{
    view->editors().show (Editor::notes);
    view->state().selectTrack (2);
    frame();
    CHECK (hints().shows (Topic::addNote));
    view->editors().show (Editor::mixer);
    CHECK (hints().shows (Topic::none));
    view->editors().show (Editor::notes);
    fill (2);
    CHECK_FALSE (hints().shows (Topic::addNote));

    // Looking at another pattern isn't following the hint.
    view->state().selectTrack (1);
    frame();
    CHECK (hints().shows (Topic::addNote));
    view->state().selectTrack (2);
    frame();
    view->state().selectTrack (1);
    frame();
    CHECK (hints().shows (Topic::addNote));
}

TEST_CASE_METHOD (Beginner, "clicking the same note again and again tells how to remove it", "[ui][hints]")
{
    view->editors().show (Editor::notes);
    fill (1);
    transport.play();
    frame();
    transport.stop();
    frame();
    hints().noteClicked ({ 1, 1, 0, 60 });
    CHECK (hints().shows (Topic::none));
    hints().noteClicked ({ 1, 1, 0, 60 });
    CHECK (hints().shows (Topic::removeNote));
    hints().noteRemoved();
    CHECK (hints().shows (Topic::none));
}

TEST_CASE_METHOD (Beginner, "what was learned is remembered", "[ui][hints]")
{
    hints().setLearned ("0 2 0 0 0");
    view->editors().show (Editor::steps);
    frame();
    CHECK_FALSE (hints().shows (Topic::placeHits));
    CHECK (hints().learned() == "0 2 0 0 0");
}

TEST_CASE_METHOD (Beginner, "the hint bar forgets what the pointer has left", "[ui][hints]")
{
    HintBar& bar = *find<HintBar> (*view);
    const auto picture = [&] { return bar.createComponentSnapshot (bar.getLocalBounds().withWidth (600), true, 1.0f); };
    const auto isBlank = [&]
    {
        const auto image = picture();
        for (int x = 0; x < image.getWidth(); ++x)
            for (int y = 0; y < image.getHeight(); ++y) if (image.getPixelAt (x, y) != colour::ground) return false;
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
