#include "Docking.h"

using namespace daw;
using namespace daw::ui;
using test::Docking, test::item;

TEST_CASE_METHOD (Docking, "a tab dragged to the side of a view goes exactly where the preview said", "[ui][docking]")
{
    const auto song = group (View::song).getBounds();
    dragTab (View::mixer, { song.getRight() - 40, song.getCentreY() }, false);
    REQUIRE (host().dropTarget() != nullptr);
    CHECK (host().dropTarget()->words == "Right of Song");
    const auto preview = host().dropTarget()->preview;

    auto& tabs = group (View::mixer).tabs();
    tabs.mouseUp (event (tabs, {}, {}));
    CHECK_FALSE (host().isDragging());
    CHECK (group (View::mixer).getBounds() == preview);
    CHECK (views().isInFront (View::mixer));
    CHECK (views().isInFront (View::steps));                    // seen before the press on the tab, and now again
    CHECK (view->focused() == View::mixer);
}

TEST_CASE_METHOD (Docking, "Escape in the middle of a drag leaves everything as it was, at once", "[ui][docking]")
{
    view->perform (Action::maximizeNotes);
    const auto before = text();
    const auto area = group (View::notes).getBounds();
    dragTab (View::notes, { 60, 300 }, false);
    REQUIRE (host().isDragging());
    CHECK_FALSE (views().isMaximized());
    CHECK (view->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK_FALSE (host().isDragging());
    CHECK (text() == before);
    CHECK (group (View::notes).getBounds() == area);

    // The button is still down. Neither moving on nor letting go does anything.
    auto& tabs = group (View::notes).tabs();
    tabs.mouseDrag (event (tabs, { -300, 100 }, {}));
    CHECK_FALSE (host().isDragging());
    tabs.mouseUp (event (tabs, { -300, 100 }, {}));
    CHECK (text() == before);

    // The next drag is a new one.
    dragTab (View::notes, { 60, 300 });
    CHECK (text() != before);
}

TEST_CASE_METHOD (Docking, "a drag ends when its view closes, and goes on when another one does", "[ui][docking]")
{
    views().open (View::proposals);
    views().open (View::history);

    SECTION ("a tab")
    {
        dragTab (View::history, { 300, 300 }, false);
        REQUIRE (host().dropTarget() != nullptr);
        auto& tabs = group (View::history).tabs();
        views().close (View::history);
        CHECK_FALSE (host().isDragging());
        const auto before = text();
        tabs.mouseDrag (event (tabs, { -300, 300 }, {}));
        tabs.mouseUp (event (tabs, { -300, 300 }, {}));
        CHECK (text() == before);
        dragTab (View::proposals, { 300, 300 });        // the next drag is a new one
        CHECK (text() != before);
    }

    SECTION ("a whole group")
    {
        auto& tabs = group (View::history).tabs();
        drag (tabs, tabs.freeArea().getCentre(), tabs.getLocalPoint (&host(), juce::Point<int> (300, 300)), left, false);
        REQUIRE (host().isDragging());
        views().change ([] (auto& l) { l.close (View::proposals); l.close (View::history); });
        CHECK_FALSE (host().isDragging());
        tabs.mouseDrag (event (tabs, { -300, 300 }, {}));
        tabs.mouseDrag (event (tabs, { 4, 400 }, {}));
        tabs.mouseUp (event (tabs, { 4, 400 }, {}));
        CHECK_FALSE (views().isOpen (View::history));
    }

    SECTION ("another view")
    {
        dragTab (View::mixer, { group (View::history).getBounds().getCentreX(), 14 }, false);
        REQUIRE (host().dropTarget() != nullptr);
        views().change ([] (auto& l) { l.close (View::proposals); l.close (View::history); });
        REQUIRE (host().isDragging());
        REQUIRE (host().dropTarget() != nullptr);
        CHECK (host().dropTarget()->words == "Above Song");
        const auto preview = host().dropTarget()->preview;
        auto& tabs = group (View::mixer).tabs();
        tabs.mouseUp (event (tabs, {}, {}));
        CHECK (group (View::mixer).getBounds() == preview);
    }
}

TEST_CASE_METHOD (Docking, "with a view or an edge in the hand, undo takes that back and nothing else happens", "[ui][docking]")
{
    REQUIRE (session.canUndo());
    const auto revision = session.revision();
    dragTab (View::mixer, { 300, 300 }, false);
    auto& tabs = group (View::mixer).tabs();
    const auto dragged = text();
    view->perform (Action::showHistory);
    CHECK (text() == dragged);
    REQUIRE (host().isDragging());
    view->perform (Action::undo);
    CHECK_FALSE (host().isDragging());
    tabs.mouseUp (event (tabs, {}, {}));
    CHECK (session.revision() == revision);

    const int height = group (View::song).getHeight();
    auto& edge = *host().edges().front();
    drag (edge, { 100, 2 }, { 100, 62 }, left, false);
    REQUIRE (group (View::song).getHeight() == height + 60);
    view->perform (Action::undo);
    CHECK (group (View::song).getHeight() == height);
    edge.mouseDrag (event (edge, { 100, 90 }, { 100, 2 }));
    edge.mouseUp (event (edge, { 100, 90 }, { 100, 2 }));
    CHECK (group (View::song).getHeight() == height);
    CHECK (session.revision() == revision);
    CHECK (views().layout().main.contains (View::mixer));

    view->perform (Action::undo);                       // with empty hands it is the project's again
    CHECK (session.revision() != revision);

    // Also when the project has nothing to undo.
    while (session.canUndo()) REQUIRE (session.undo());
    const auto canUndo = [this]
    {
        juce::ApplicationCommandInfo info ((int) Action::undo);
        view->getCommandInfo ((int) Action::undo, info);
        return (info.flags & juce::ApplicationCommandInfo::isDisabled) == 0;
    };
    CHECK_FALSE (canUndo());
    drag (edge, { 100, 2 }, { 100, 62 }, left, false);
    CHECK (canUndo());
    view->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
    CHECK (group (View::song).getHeight() == height);
}

TEST_CASE_METHOD (Docking, "an edge in the hand lets go when the layout changes elsewhere", "[ui][docking]")
{
    auto& edge = *host().edges().front();
    drag (edge, { 100, 2 }, { 100, 62 }, left, false);
    views().open (View::proposals);
    const auto before = text();
    edge.mouseDrag (event (edge, { 100, 90 }, { 100, 2 }));
    edge.mouseUp (event (edge, { 100, 90 }, { 100, 2 }));
    CHECK (text() == before);
}

TEST_CASE_METHOD (Docking, "tabs are sorted by dragging, and the empty part of the row takes the whole group", "[ui][docking]")
{
    const auto tabs = group (View::steps).getBounds();
    dragTab (View::steps, { tabs.getX() + group (View::steps).tabs().placeOf (3).getRight() - 4, tabs.getY() + 10 });
    CHECK (views().layout().group (View::steps)->views == std::vector { View::notes, View::sound, View::mixer, View::steps });

    auto& strip = group (View::steps).tabs();
    REQUIRE (strip.freeArea().getWidth() > 20);
    drag (strip, strip.freeArea().getCentre(), strip.getLocalPoint (&host(), juce::Point<int> (4, 400)));
    CHECK (group (View::steps).getX() == 0);
    CHECK (group (View::steps).getHeight() == host().getHeight());
    CHECK (views().layout().group (View::steps)->views.size() == 4);
}

TEST_CASE_METHOD (Docking, "the caption beside the tabs takes the group along too", "[ui][docking]")
{
    REQUIRE (session.run ("device.add(t1, 'filter')", {}));
    view->state().selectTrack (1);
    views().open (View::sound);
    auto& g = group (View::sound);
    auto* handle = g.getComponentAt (g.tabs().getRight() + 40, 10);
    REQUIRE (handle != nullptr);
    REQUIRE (handle != &g);
    drag (*handle, { 20, 5 }, handle->getLocalPoint (&host(), juce::Point<int> (4, 300)));
    CHECK (group (View::sound).getX() == 0);
    CHECK (views().layout().group (View::sound)->views.size() == 4);
}

TEST_CASE_METHOD (Docking, "the song is moved by its name, and never closes the window", "[ui][docking]")
{
    auto& song = view->song();
    auto* handle = host().groupOf (View::song)->getComponentAt (song.titleArea().getCentre());
    REQUIRE (handle != nullptr);
    REQUIRE (handle != &song);
    drag (*handle, { 5, 5 }, handle->getLocalPoint (&host(), juce::Point<int> (600, host().getHeight() - 4)));
    CHECK (group (View::song).getY() > group (View::steps).getY());

    for (auto v : views().layout().openViews()) views().close (v);
    CHECK (views().layout().openViews().size() == 1);
}

TEST_CASE_METHOD (Docking, "an edge is dragged, comes back the same way, and is reset by a double click", "[ui][docking]")
{
    const int height = group (View::steps).getHeight();
    auto& edge = *host().edges().front();
    drag (edge, { 100, 2 }, { 100, 62 }, left, false);
    CHECK (group (View::steps).getHeight() == height - 60);
    edge.mouseDrag (event (edge, { 100, 700 }, { 100, 2 }));
    frame();
    CHECK (group (View::steps).getHeight() == layout::tabRow);
    edge.mouseDrag (event (edge, { 100, 3 }, { 100, 2 }));
    edge.mouseUp (event (edge, { 100, 3 }, { 100, 2 }));
    CHECK (group (View::steps).getHeight() == height - 1);
    edge.mouseDoubleClick (event (edge, { 1, 1 }, { 1, 1 }));
    CHECK (group (View::steps).getHeight() == height);
}

TEST_CASE_METHOD (Docking, "the layout and what the views show outlive the project", "[ui][docking]")
{
    views().move (View::mixer, { layout::Place::Kind::edge, {}, layout::Side::left, -1, 400 }, false);
    views().open (View::notes);
    const auto before = text();
    makeView();
    CHECK (text() == before);
    CHECK (group (View::mixer).getBounds().getX() == 0);

    // And the program, as text.
    Layouts next;
    next.read (layouts.toText());
    REQUIRE (next.current());
    CHECK (next.current()->toText() == before);
}

TEST_CASE ("text that can't be read gives the usual layout and leaves the rest alone", "[ui][docking]")
{
    Layouts kept;
    kept.read ("chosen Nothing like it\nnow\nmain rows(song\nown Good\nmain column(song steps*+notes+sound+mixer:300)\nclosed library edge left:280\nclosed proposals edge right:268\nclosed history tab 1 proposals\nown Bad\nmain song+song\n");
    CHECK_FALSE (kept.current());
    CHECK (kept.chosen() == Layouts::standard);
    CHECK (kept.own() == juce::StringArray ("Good"));
    kept.read ({});
    CHECK_FALSE (kept.current());
}

TEST_CASE_METHOD (Docking, "layouts are chosen, saved under a name, and reset", "[ui][docking]")
{
    views().choose ("Mixing");
    CHECK (views().isInFront (View::mixer));
    const auto mixing = text();
    views().close (View::mixer);
    views().reset();
    CHECK (text() == mixing);

    views().open (View::history);
    views().saveAs ("Mine");
    views().choose (Layouts::standard);
    CHECK_FALSE (views().isOpen (View::history));

    auto menu = layoutmenu::forLayouts (views(), *view);
    CHECK (item (menu, "Standard").isTicked);
    item (menu, "Mine").action();
    CHECK (views().layout() == layouts.find ("Mine", {}));

    menu = layoutmenu::forLayouts (views(), *view);
    CHECK (item (menu, "Mine").isTicked);
    item (menu, "Delete Mine").action();
    CHECK (layouts.own().isEmpty());
    CHECK (layouts.chosen() == Layouts::standard);
}

TEST_CASE_METHOD (Docking, "the menu of a tab does all of it without dragging", "[ui][docking]")
{
    const auto usual = text();
    const auto choose = [&] (View v, const char* name) { const auto row = item (layoutmenu::forView (views(), v), name); INFO (name); REQUIRE (row.isEnabled); row.action(); };

    choose (View::mixer, "Move to the right");
    CHECK (group (View::mixer).getRight() == host().getWidth());
    CHECK_FALSE (item (layoutmenu::forView (views(), View::mixer), "Move to the right").isEnabled);
    choose (View::mixer, "Steps");
    CHECK (views().layout().group (View::mixer) == views().layout().group (View::steps));
    choose (View::mixer, "Move to the top");
    choose (View::mixer, "Put back");
    CHECK (views().layout().group (View::mixer) == views().layout().group (View::steps));

    choose (View::mixer, "Maximize");
    CHECK (views().isMaximized());
    choose (View::mixer, "Restore");
    choose (View::mixer, "Fold");
    CHECK_FALSE (views().isInFront (View::mixer));
    choose (View::mixer, "Unfold");
    choose (View::mixer, "Close");
    CHECK_FALSE (views().isOpen (View::mixer));
    view->perform (Action::showMixer);
    CHECK (views().isInFront (View::mixer));
    CHECK (views().layout().group (View::mixer) == views().layout().group (View::steps));

    view->views().choose (Layouts::standard);
    CHECK (text() == usual);
}

TEST_CASE_METHOD (Docking, "the last row of the View menu has the same", "[ui][docking]")
{
    Menus* menus = nullptr;
    auto* bar = find<juce::MenuBarComponent> (*view);
    REQUIRE (bar != nullptr);
    menus = dynamic_cast<Menus*> (bar->getModel());
    REQUIRE (menus != nullptr);
    view->perform (Action::showNotes);
    const auto names = menus->getMenuBarNames();
    const auto menu = menus->getMenuForIndex (names.indexOf ("View"), "View");
    CHECK (item (menu, "Piano roll view").subMenu != nullptr);
    CHECK (item (menu, "Layout").subMenu != nullptr);
}

TEST_CASE_METHOD (Docking, "wherever a view is, it takes keys, edits, undo and Escape", "[ui][docking]")
{
    view->state().selectTrack (1);
    REQUIRE (session.run ("clip.add(t1, at=1, len=1bar, notes='1')", {}));
    view->state().selectTrack (1);
    views().move (View::steps, { layout::Place::Kind::edge, {}, layout::Side::left, -1, 560 }, false);
    REQUIRE (views().isInFront (View::notes));
    auto& rows = dynamic_cast<StepsView&> (*views().pane (View::steps)).rows();
    const auto revision = session.revision();
    drag (rows, { StepsCanvas::headerWidth + 40, 15 }, { rows.getWidth() - 10, 15 }, left, false);
    CHECK (session.isInGesture());
    view->perform (Action::undo);
    CHECK_FALSE (session.isInGesture());
    CHECK (session.revision() == revision);

    // Another view has the keyboard, yet Escape reaches the one in which the mouse is busy.
    view->perform (Action::showArrangement);
    drag (rows, { StepsCanvas::headerWidth + 40, 15 }, { rows.getWidth() - 10, 15 }, left, false);
    REQUIRE (session.isInGesture());
    view->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
    CHECK_FALSE (session.isInGesture());
}

TEST_CASE_METHOD (Docking, "the next and the previous view get the keyboard in the order they are seen", "[ui][docking]")
{
    views().open (View::proposals);
    CHECK (views().inFront() == std::vector { View::song, View::steps, View::proposals });
    for (auto v : { View::steps, View::proposals, View::song })
    {
        view->perform (Action::nextView);
        CHECK (view->focused() == v);
    }
    view->perform (Action::previousView);
    CHECK (view->focused() == View::proposals);
}

TEST_CASE_METHOD (Docking, "sheets glide to their places, and the view in them is laid out once", "[ui][docking]")
{
    motion::isReduced = false;
    const auto before = group (View::song).getBounds();
    views().open (View::proposals);
    auto& g = group (View::song);
    CHECK (g.getBounds() == before);
    CHECK (view->song().getWidth() == before.getWidth());       // still the larger one, and cut off
    frame();
    CHECK (g.getWidth() < before.getWidth());
    CHECK (g.getWidth() > g.target().getWidth());
    CHECK (view->song().getWidth() == before.getWidth());
    settle();
    CHECK (g.getBounds() == g.target());
    CHECK (view->song().getWidth() == g.target().getWidth());

    // A new size of the window is followed at once.
    view->setSize (1300, 900);
    CHECK (g.getBounds() == g.target());
    motion::isReduced = true;
}

TEST_CASE_METHOD (Docking, "proposals come to the front when one arrives, and only then are marked", "[ui][docking][review]")
{
    views().open (View::proposals);
    views().open (View::history);
    REQUIRE (views().isInFront (View::history));
    REQUIRE (proposals.create ("t1.vol = -3dB", "Quieter", "agent"));
    CHECK (views().isInFront (View::proposals));
    CHECK (view->focused() != View::proposals);
}

TEST_CASE ("a chosen track opens in the editor that fits it, or the one last chosen for it", "[ui][docking]")
{
    test::UiFixture ui { "k = track.add('Kick'); device.add(k, 'drum'); clip.add(k, at=1, len=1bar, notes='1 3')\n"
                         "b = track.add('Bass'); device.add(b, 'fm'); clip.add(b, at=1, len=1bar, notes='A1@1')" };
    REQUIRE (ui.problem.empty());
    auto& workspace = ui.view->state();
    auto& views = ui.view->views();
    const auto numberOf = [&] (const juce::String& name) { for (auto& t : workspace.scene.trackList()) if (t.name == name) return t.number; return 0; };
    const int kick = numberOf ("Kick"), bass = numberOf ("Bass");
    REQUIRE (workspace.viewFor (kick) == View::steps);
    REQUIRE (workspace.viewFor (bass) == View::notes);

    workspace.selectTrack (bass);
    ui.view->perform (Action::showNotes);
    workspace.selectTrack (kick);
    CHECK (views.isInFront (View::steps));
    CHECK (ui.view->focused() == View::steps);
    workspace.selectTrack (bass);
    CHECK (views.isInFront (View::notes));

    // A drum may be played in the piano roll, and is shown there again.
    workspace.selectTrack (kick);
    ui.view->perform (Action::showNotes);
    workspace.selectTrack (bass);
    CHECK (views.isInFront (View::notes));
    workspace.selectTrack (kick);
    CHECK (views.isInFront (View::notes));

    // The mixer stays, whatever is chosen.
    ui.view->perform (Action::showMixer);
    workspace.selectTrack (bass);
    CHECK (views.isInFront (View::mixer));
}
