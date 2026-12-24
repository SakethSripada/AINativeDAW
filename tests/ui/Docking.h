#pragma once

#include "UiFixture.h"
#include "ui/shell/LayoutMenu.h"
#include <catch2/catch_test_macros.hpp>

namespace daw::test
{
using namespace daw::ui;

/** The window with a layout that outlives it, as the application has. */
struct Docking : UiFixture
{
    Docking() : UiFixture ("k = track.add('Kick'); b = track.add('Bass')\nclip.add(b, at=1, len=2bar, notes='A1@1:2')")
    {
        REQUIRE (problem.empty());
        makeView();
    }

    void makeView()
    {
        view.reset();
        MainView::Host host;
        host.proposals = &proposals;
        host.layouts = &layouts;
        view = std::make_unique<MainView> (session, transport, std::move (host));
        view->setVisible (true);
        view->setSize (1440, 900);
    }

    Views& views()                              { return view->views(); }
    LayoutHost& host()                          { return view->layoutHost(); }
    ViewGroup& group (View v)                   { auto* g = host().groupOf (v); REQUIRE (g != nullptr); return *g; }
    std::string text()                          { return views().layout().toText(); }

    int tabOf (View v)
    {
        const auto& g = *views().layout().group (v);
        return (int) (std::find (g.views.begin(), g.views.end(), v) - g.views.begin());
    }

    /** Takes a tab to a position in the area of the views. */
    void dragTab (View v, juce::Point<int> to, bool shouldRelease = true)
    {
        auto& tabs = group (v).tabs();
        const auto from = tabs.placeOf (tabOf (v)).getCentre();
        drag (tabs, from, tabs.getLocalPoint (&host(), to), left, shouldRelease);
    }

    /** The one that folds a group or opens it. */
    Button* buttonOf (View v)
    {
        for (auto* c : group (v).getChildren())
            if (auto* b = dynamic_cast<Button*> (c); b != nullptr && b->isVisible() && b->getName() == "Hide the view") return b;
        return nullptr;
    }

    /** One after another until everything has arrived. */
    static void settle()                        { for (int i = 0; i < 60; ++i) frame(); }

    static constexpr int left = juce::ModifierKeys::leftButtonModifier;
    Layouts layouts;
};

/** The row of a menu with a name. */
inline juce::PopupMenu::Item item (const juce::PopupMenu& menu, const juce::String& name)
{
    for (juce::PopupMenu::MenuItemIterator i (menu, true); i.next();) if (i.getItem().text == name) return i.getItem();
    FAIL ("no row " + name);
    return {};
}
}
