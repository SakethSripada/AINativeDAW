#include "Docking.h"
#include "ui/shell/LayoutMenu.h"

using namespace daw;
using namespace daw::ui;
using test::Docking;

TEST_CASE_METHOD (Docking, "a view goes into a window of its own and back to its tab", "[ui][docking][windows]")
{
    const auto before = view->views().layout().main;
    view->perform (Action::showMixer);
    view->perform (Action::ownWindow);

    auto* window = view->viewWindows().of (View::mixer);
    REQUIRE (window != nullptr);
    CHECK (views().isInWindow (View::mixer));
    CHECK (views().isInFront (View::mixer));
    CHECK_FALSE (views().isOpen (View::mixer));
    CHECK (window->isParentOf (views().pane (View::mixer)));
    CHECK (views().pane (View::mixer)->isVisible());
    CHECK (view->focused() == View::mixer);

    view->perform (Action::ownWindow);
    CHECK (view->viewWindows().of (View::mixer) == nullptr);
    CHECK (views().isOpen (View::mixer));
    CHECK (layout::hasSameGroups (views().layout().main, before));
    CHECK (group (View::mixer).isParentOf (views().pane (View::mixer)));
}

TEST_CASE_METHOD (Docking, "a closed window opens again as a window, at its place", "[ui][docking][windows]")
{
    views().detach (View::notes, { 300, 200, 900, 500 });
    REQUIRE (view->viewWindows().of (View::notes) != nullptr);
    CHECK (view->viewWindows().of (View::notes)->getBounds() == juce::Rectangle<int> (300, 200, 900, 500));

    view->viewWindows().of (View::notes)->closeButtonPressed();
    CHECK_FALSE (views().isInFront (View::notes));
    CHECK_FALSE (views().pane (View::notes)->isVisible());
    CHECK (view->focused() != View::notes);

    view->perform (Action::showNotes);
    REQUIRE (view->viewWindows().of (View::notes) != nullptr);
    CHECK (view->viewWindows().of (View::notes)->getBounds() == juce::Rectangle<int> (300, 200, 900, 500));

    // The key of a view that is in use puts it away, as in the main window.
    view->perform (Action::showNotes);
    CHECK_FALSE (views().isInWindow (View::notes));
    CHECK (views().layout().isDetached (View::notes));
}

TEST_CASE_METHOD (Docking, "a tab dropped outside of the window opens there", "[ui][docking][windows]")
{
    dragTab (View::mixer, { view->getWidth() + 300, 400 });
    REQUIRE (views().isInWindow (View::mixer));
    CHECK (views().windowBounds (View::mixer).getX() > view->getWidth());
}

TEST_CASE_METHOD (Docking, "the last view stays in the main window", "[ui][docking][windows]")
{
    for (int i = numViews; --i >= 0;) views().detach ((View) i);
    CHECK (views().layout().openViews().size() == 1);
    CHECK_FALSE (views().canDetach (views().layout().openViews().front()));
    view->takeFocus();
    CHECK_FALSE (views().isInWindow (view->focused()));

    // The usual layout has all of them in one window, and none is lost.
    views().choose (Layouts::standard);
    for (int i = 0; i < numViews; ++i) CHECK_FALSE (views().isInWindow ((View) i));
    CHECK (views().isOpen (View::mixer));
}

TEST_CASE ("windows are part of the saved layout", "[ui][layout][windows]")
{
    auto l = layout::Layout::usual ({ 0, 0, 1400, 800 });
    REQUIRE (l.detach (View::mixer));
    l.window (View::mixer).bounds = { -1200, 40, 900, 600 };
    REQUIRE (l.detach (View::notes));
    l.close (View::notes);

    const auto read = layout::Layout::parse (l.toText());
    REQUIRE (read);
    CHECK (*read == l);
    CHECK (read->isInWindow (View::mixer));
    CHECK (read->isDetached (View::notes));
    CHECK_FALSE (read->isInWindow (View::notes));
    CHECK_FALSE (layout::Layout::parse (l.toText() + "\nwindow mixer sideways 1 2 3 4"));

    l.dock (View::mixer);
    CHECK (l.isOpen (View::mixer));
    CHECK (l.group (View::mixer)->contains (View::steps));
}
