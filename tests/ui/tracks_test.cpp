#include "PaintMarks.h"
#include "SongFixture.h"
#include "ui/support/TrackActions.h"
#include "ui/support/TrackMenu.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using namespace daw::test::song;
using Catch::Approx;

namespace
{
/** Four tracks in a row, of which the second and third are a group's. */
struct Tracks : test::UiFixture
{
    Tracks() : UiFixture (R"(a = track.add('A')
b = track.add('B')
c = track.add('C')
g = track.group('G', [b, c])
d = track.add('D')
e = track.add('E')
for_a = device.add(a, 'wavetable')
for_b = device.add(b, 'wavetable')
clip.add(a, at=1, notes='C4@1:4')
clip.add(b, at=1, notes='C4@1:4'))")
    {
        INFO (problem);
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        view->views().fold (View::steps);
        view->song().refresh();
    }

    TrackList& list()                       { return view->song().trackList(); }
    ArrangementLayout& layout()             { return view->song().timeline().layout; }
    const Scene& scene()                    { return view->state().scene; }
    ui::Selection& selection()              { return view->state().selection; }
    int top (int track)                     { const auto* row = layout().rowOf (track); REQUIRE (row != nullptr); return row->y - view->song().viewState().top(); }
    juce::Point<int> name (int track)       { return { 60, top (track) + 14 }; }

    juce::Point<int> light (int track)      { return { 40, top (track) + 38 }; }

    std::string order()
    {
        std::string text;
        for (auto& t : scene().trackList()) text += std::string ((std::size_t) t.depth, '.') + t.name.toStdString() + " ";
        return text;
    }

    static constexpr int a = 1, b = 2, c = 3, g = 4, d = 5, e = 6;
    static constexpr int left = juce::ModifierKeys::leftButtonModifier, ctrl = left | juce::ModifierKeys::commandModifier,
                         shift = left | juce::ModifierKeys::shiftModifier, alt = left | juce::ModifierKeys::altModifier;
};
}

TEST_CASE_METHOD (Tracks, "a click on a row selects, and only a drag of its knob moves the level", "[ui][tracks]")
{
    REQUIRE (session.run ("t1.vol = -6", {}));
    const auto revision = session.revision();
    for (int x = 4; x < list().getWidth() - 8; x += 3)
    {
        const juce::Point<int> p { x, top (a) + 18 };
        selection().setTrack (d);
        click (list(), p);
        CHECK (selection().track() == a);
    }
    CHECK (session.revision() == revision);

    int knob = 0;
    for (int x = 40; x < list().getWidth(); ++x) if (list().hintAt ({ x, top (a) + 33 }, {}).subject.contains ("dB")) { knob = x + 4; break; }
    REQUIRE (knob > 0);
    drag (list(), { knob, top (a) + 33 }, { knob, top (a) + 63 });
    CHECK (scene().track (a)->volume < -8.0);
    CHECK (session.revision() == revision + 1);
}

TEST_CASE_METHOD (Tracks, "a right click on the light hears only this track, and the next one brings the others back", "[ui][tracks]")
{
    list().mouseDown (event (list(), light (a), light (a), juce::ModifierKeys::rightButtonModifier));
    CHECK (scene().isHeard (a));
    CHECK_FALSE (scene().isHeard (d));
    list().mouseDown (event (list(), light (a), light (a), juce::ModifierKeys::rightButtonModifier));
    CHECK (scene().isHeard (d));
}

TEST_CASE_METHOD (Tracks, "the colored part of a row opens its sound", "[ui][tracks]")
{
    REQUIRE_FALSE (view->views().isInFront (View::sound));
    click (list(), { 10, top (a) + 28 });
    CHECK (view->views().isInFront (View::sound));
    CHECK (selection().track() == a);
}

TEST_CASE_METHOD (Tracks, "pan is in the row", "[ui][tracks]")
{
    int knob = 0;
    for (int x = 40; x < list().getWidth(); ++x) if (list().hintAt ({ x, top (a) + 33 }, {}).subject.contains ("pan")) { knob = x + 6; break; }
    REQUIRE (knob > 0);
    drag (list(), { knob, top (a) + 33 }, { knob + 30, top (a) + 33 });
    CHECK (scene().track (a)->pan == Approx (40.0));
    click (list(), { knob, top (a) + 33 }, alt);
    CHECK (scene().track (a)->pan == 0.0);
}

TEST_CASE_METHOD (Tracks, "several tracks are selected and changed at once", "[ui][tracks]")
{
    click (list(), name (a));
    click (list(), name (d), shift);
    CHECK (selection().tracks() == std::vector { a, b, c, g, d });
    click (list(), name (a));                               // one of them, without a drag
    CHECK (selection().tracks() == std::vector { a });
    click (list(), name (d), ctrl);
    CHECK (selection().tracks() == std::vector { a, d });

    // The lights of one of them stand for all.
    const auto revision = session.revision();
    click (list(), light (d));
    CHECK (scene().track (a)->mute);
    CHECK (scene().track (d)->mute);
    CHECK_FALSE (scene().track (e)->mute);
    CHECK (session.revision() == revision + 1);

    // The lower edge sets the height of both.
    const int edge = top (a) + layout().rowOf (a)->height - 2;
    drag (list(), { 60, edge }, { 60, edge + 20 });
    CHECK (layout().rowOf (a)->height == ArrangementState::trackHeight + 20);
    CHECK (layout().rowOf (d)->height == ArrangementState::trackHeight + 20);
    CHECK (layout().rowOf (e)->height == ArrangementState::trackHeight);

    auto& w = view->state();
    trackactions::duplicate (w, trackactions::chosen (w, a));
    CHECK (order() == "A G .B .C D A copy D copy E ");
    CHECK (selection().tracks().size() == 2);
    trackactions::remove (w, trackactions::chosen (w, selection().track()));
    CHECK (order() == "A G .B .C D E ");

    selection().setTracks ({ a, e }, a);
    trackactions::group (w, trackactions::chosen (w, a));
    CHECK (order() == "Group .A .E G .B .C D ");
    trackactions::ungroup (w, { selection().track() });
    CHECK (order() == "A E G .B .C D ");
}

TEST_CASE_METHOD (Tracks, "keys and the menu bar act on all selected tracks in one step", "[ui][tracks]")
{
    const auto does = [&] (Action action, std::vector<int> tracks)
    {
        selection().setTracks (tracks, tracks.front());
        const auto before = session.revision();
        view->perform (action);
        CHECK (session.revision() == before + 1);
    };

    does (Action::muteTrack, { a, d });
    CHECK (scene().track (a)->mute);
    CHECK (scene().track (d)->mute);
    CHECK_FALSE (scene().track (e)->mute);
    does (Action::soloTrack, { a, d });
    CHECK (scene().track (a)->solo);
    CHECK (scene().track (d)->solo);

    does (Action::duplicateTrack, { a, d });
    CHECK (order() == "A G .B .C D A copy D copy E ");
    CHECK (selection().tracks().size() == 2);           // the copies, so that Delete takes them away again
    view->perform (Action::deleteTrack);
    CHECK (order() == "A G .B .C D E ");

    const auto colors = std::pair (scene().track (a)->color, scene().track (e)->color);
    does (Action::groupTracks, { a, e });
    CHECK (order() == "Group .A .E G .B .C D ");
    CHECK (std::pair (scene().track (a)->color, scene().track (e)->color) == colors);
    CHECK (layout().rowOf (selection().track())->height == ArrangementState::trackHeight);      // it has no clips to show
}

TEST_CASE_METHOD (Tracks, "the menu of a track acts on all that are selected", "[ui][tracks]")
{
    const auto texts = [&] (int track)
    {
        juce::StringArray found;
        const auto menu = trackMenu (view->state(), list(), track, [] {});
        for (juce::PopupMenu::MenuItemIterator i (menu); i.next();) found.add (i.getItem().text);
        return found;
    };

    selection().setTracks ({ a, d }, a);
    CHECK (texts (a).contains ("2 tracks"));
    CHECK (texts (a).contains ("Hear only these tracks"));
    CHECK (texts (e).contains ("Hear only this track"));

    const auto canChangeSound = [&] (int track)
    {
        const auto menu = trackMenu (view->state(), list(), track, [] {});
        for (juce::PopupMenu::MenuItemIterator i (menu); i.next();) if (i.getItem().text == "Change sound...") return i.getItem().isEnabled;
        return false;
    };
    CHECK (canChangeSound (e));
    CHECK_FALSE (canChangeSound (a));                   // two are selected
    CHECK_FALSE (canChangeSound (scene().track (b)->parent));

    const auto menu = trackMenu (view->state(), list(), a, [] {});
    for (juce::PopupMenu::MenuItemIterator i (menu); i.next();)
        if (auto* swatches = i.getItem().customComponent.get())
        {
            int width = 0, height = 0;
            swatches->getIdealSize (width, height);
            swatches->setSize (width, height);
            swatches->mouseUp (event (*swatches, { 20, 14 }, { 20, 14 }));
        }
    CHECK (scene().track (a)->color == trackPalette()[0].color);
    CHECK (scene().track (d)->color == trackPalette()[0].color);
}

TEST_CASE_METHOD (Tracks, "Alt and S hears only one track and brings back the solos", "[ui][tracks]")
{
    REQUIRE (session.run ("t5.solo = on; t6.solo = on", {}));
    const auto s = light (a).translated (22, 0);
    click (list(), s, alt);
    CHECK (scene().track (a)->solo);
    CHECK_FALSE (scene().track (d)->solo);
    CHECK (scene().isHeard (a));
    CHECK_FALSE (scene().isHeard (b));
    click (list(), s, alt);
    CHECK_FALSE (scene().track (a)->solo);
    CHECK (scene().track (d)->solo);
    CHECK (scene().track (e)->solo);

    // "Solo off" is there to press while anything is soloed.
    juce::Button* off = nullptr;
    for (auto* child : view->song().getChildren()) if (auto* button = dynamic_cast<ui::Button*> (child); button != nullptr && button->getName() == "Hear all tracks") off = button;
    REQUIRE (off != nullptr);
    CHECK (off->isVisible());
    off->onClick();
    CHECK_FALSE (trackactions::isAnySoloed (scene()));
    CHECK_FALSE (off->isVisible());
}

TEST_CASE_METHOD (Tracks, "clips of tracks that can't be heard are dimmed", "[ui][tracks]")
{
    auto& canvas = view->song().timeline();
    const auto light = [&] (int track)
    {
        juce::Image image (juce::Image::ARGB, canvas.getWidth(), canvas.getHeight(), true, juce::SoftwareImageType());
        juce::Graphics graphics (image);
        canvas.repaint();
        canvas.paintEntireComponent (graphics, false);
        return image.getPixelAt (60, top (track) + 30).getPerceivedBrightness();
    };

    const float a0 = light (a), b0 = light (b), ground = color::canvas.getPerceivedBrightness();
    REQUIRE (session.run ("t1.solo = on", {}));
    CHECK (light (a) == a0);
    CHECK (light (b) - ground == Approx ((b0 - ground) * unheard).margin (0.02));
}

//==============================================================================
TEST_CASE_METHOD (Tracks, "rows are dragged past others, into groups and out of them", "[ui][tracks][gesture]")
{
    CHECK (order() == "A G .B .C D E ");
    const auto revision = session.revision();

    // The first moves the row to where another one is, the second to right behind it.
    const auto onto = [&] (int track) { return juce::Point<int> (60, top (track) + 14); };
    const auto behind = [&] (int track) { return onto (track).translated (0, layout().rowOf (track)->height); };
    drag (list(), name (a), onto (d));
    CHECK (order() == "G .B .C D A E ");
    CHECK (session.revision() == revision + 1);
    REQUIRE (session.undo());

    drag (list(), name (e), behind (b));                    // between two of a group is in it
    CHECK (order() == "A G .B .E .C D ");
    REQUIRE (session.undo());

    drag (list(), name (e), { 60, top (b) + 2 });           // and so is right below its header
    CHECK (order() == "A G .E .B .C D ");
    REQUIRE (session.undo());

    drag (list(), name (c), { 60 - 30, top (c) + 18 });     // to the left is out of it
    CHECK (order() == "A G .B C D E ");
    REQUIRE (session.undo());

    drag (list(), name (d), { 60 + 30, top (d) + 10 });     // and to the right into it
    CHECK (order() == "A G .B .C .D E ");
    REQUIRE (session.undo());

    selection().setTracks ({ a, d }, a);
    drag (list(), name (d), { 60, 1000 });
    CHECK (order() == "G .B .C E A D ");
    REQUIRE (session.undo());

    // Back where it was is no change, and neither is Escape.
    drag (list(), name (a), onto (d), left, false);
    CHECK (order() != "A G .B .C D E ");
    CHECK (view->song().stepBack());
    CHECK (order() == "A G .B .C D E ");
    CHECK (layout().rows()[0].y == 0);
    CHECK (session.revision() == revision + 12);
}

TEST_CASE_METHOD (Tracks, "a held row stays at the pointer while the others make room", "[ui][tracks][motion]")
{
    motion::isReduced = false;
    const auto grab = name (a);
    const int startOfD = top (d), height = layout().rowOf (a)->height;
    drag (list(), grab, { grab.x, top (d) + 10 }, left, false);
    CHECK (top (a) == startOfD + 10 - 14);
    CHECK (layout().isLifted (a));

    bool wasBetween = false;
    for (int i = 0; i < 40; ++i) { frame(); wasBetween = wasBetween || (top (d) < startOfD && top (d) > startOfD - height); }
    CHECK (wasBetween);
    CHECK (top (d) == startOfD - height);

    list().mouseUp (event (list(), { grab.x, startOfD + 10 }, grab));
    for (int i = 0; i < 40; ++i) frame();
    CHECK_FALSE (layout().isMoving());
    CHECK (top (a) == startOfD);
    motion::isReduced = true;

    test::PaintMarks marks (*view);
    for (int i = 0; i < 5; ++i) frame();
    CHECK (marks.isEmpty());
}

TEST_CASE_METHOD (Tracks, "the keys and the main menu act on all selected tracks", "[ui][tracks]")
{
    const auto choose = [&] { selection().setTracks ({ a, d }, a); };
    choose();
    view->perform (Action::muteTrack);
    CHECK (scene().track (a)->mute);
    CHECK (scene().track (d)->mute);
    CHECK_FALSE (scene().track (e)->mute);
    REQUIRE (session.undo());
    CHECK_FALSE (scene().track (a)->mute);
    CHECK_FALSE (scene().track (d)->mute);

    choose();
    view->perform (Action::soloTrack);
    CHECK (scene().track (a)->solo);
    CHECK (scene().track (d)->solo);
    REQUIRE (session.undo());

    const auto before = order();
    choose();
    view->perform (Action::duplicateTrack);
    CHECK (scene().trackList().size() == 8);
    REQUIRE (session.undo());
    CHECK (order() == before);

    choose();
    view->perform (Action::groupTracks);
    CHECK (scene().track (a)->parent != 0);
    CHECK (scene().track (a)->parent == scene().track (d)->parent);
    REQUIRE (session.undo());

    choose();
    view->perform (Action::deleteTrack);
    CHECK (scene().track (a) == nullptr);
    CHECK (scene().track (d) == nullptr);
    REQUIRE (session.undo());
    CHECK (order() == before);
}

TEST_CASE_METHOD (Tracks, "rows chosen apart are put together", "[ui][tracks][gesture]")
{
    selection().setTracks ({ a, d }, a);
    drag (list(), name (a), name (a).translated (0, 6));
    CHECK (order() == "A D G .B .C E ");
}

TEST_CASE_METHOD (test::UiFixture, "a group doesn't fold while something is dragged out of it", "[ui][tracks][gesture]")
{
    REQUIRE (session.run ("k = track.add('Kick'); b = track.add('808'); g = track.group('Beat', [k, b]); p = track.add('Pad'); l = track.add('Lead'); clip.add(g, at=1, notes='Kick: 1')", {}));
    view->setSize (1600, 1000);
    view->views().fold (View::steps);
    auto& layout = view->song().timeline().layout;
    REQUIRE_FALSE (layout.isFolded (3));
    const juce::Point<int> from (60, layout.rowOf (2)->y + 14), to (60, layout.rowOf (4)->y + 14);
    drag (view->song().trackList(), from, to.translated (-60, 0));
    CHECK_FALSE (layout.isFolded (3));
    std::vector<int> order;
    for (auto& t : view->state().scene.trackList()) order.push_back (t.number);
    CHECK (order == std::vector { 3, 1, 4, 2, 5 });
}

TEST_CASE_METHOD (Tracks, "a group leaves the editors on the track of it that they showed, or on one that plays", "[ui][tracks]")
{
    view->state().selectTrack (b);
    const auto shown = view->state().target();
    REQUIRE (shown.pattern != 0);
    view->state().selectTrack (g);
    CHECK (view->state().target() == shown);

    view->state().selectTrack (a);
    CHECK (view->state().target().track == a);
    view->state().selectTrack (g);
    CHECK (view->state().target() == shown);
}
