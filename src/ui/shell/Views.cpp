#include "Views.h"

namespace daw::ui
{
Views::Views (Layouts& l) : layouts (l)
{
    for (int i = 0; i < numViews; ++i) titles[(std::size_t) i] = layout::infoOf ((View) i).title;
    now = l.current() ? *l.current() : layout::Layout::usual ({});
}

void Views::add (View v, std::unique_ptr<Pane> pane)       { panes[(std::size_t) v] = std::move (pane); }

std::optional<View> Views::viewOf (const Pane* p) const
{
    for (int i = 0; i < numViews; ++i) if (p != nullptr && pane ((View) i) == p) return (View) i;
    return {};
}

void Views::setTitle (View v, const juce::String& title)
{
    if (std::exchange (titles[(std::size_t) v], title) != title) listeners.call ([=] (Listener& l) { l.viewTitleChanged (v); });
}

Icon Views::iconOf (View v)
{
    static constexpr Icon icons[] { Icon::arrange, Icon::steps, Icon::notes, Icon::devices, Icon::mixer, Icon::library, Icon::check, Icon::history };
    return icons[(int) v];
}

Action Views::actionOf (View v)
{
    static constexpr Action actions[] { Action::showArrangement, Action::showSteps, Action::showNotes, Action::showDevices, Action::showMixer,
                                        Action::toggleBrowser, Action::showReview, Action::showHistory };
    return actions[(int) v];
}

//==============================================================================
bool Views::isInFront (View v) const
{
    return now.isInWindow (v) || std::any_of (shown.groups.begin(), shown.groups.end(), [=] (auto& g) { return g.front == v && ! g.isFolded; });
}

std::vector<View> Views::inFront() const
{
    std::vector<View> list;
    for (auto& g : shown.groups) if (! g.isFolded) list.push_back (g.front);
    for (auto& w : now.windows) if (w.isDetached && w.isOpen) list.push_back (w.view);
    return list;
}

void Views::solve()
{
    tree = now.maximized ? *now.group (*now.maximized) : now.main;
    tree.isFolded = false;
    shown = layout::solve (tree, room, now.asked);
}

void Views::setArea (juce::Rectangle<int> area)
{
    if (area == room) return;
    room = area;
    if (! layouts.current()) now = layout::Layout::usual (area);
    set (now, false);
}

void Views::set (layout::Layout next, bool shouldGlide)
{
    for (int i = 0; i < numViews; ++i) if (! has ((View) i)) next.close ((View) i);
    now = std::move (next);
    solve();
    listeners.call ([=] (Listener& l) { l.viewsChanged (shouldGlide); });
}

void Views::change (const std::function<void (layout::Layout&)>& edit, bool shouldGlide)
{
    auto next = now;
    edit (next);
    if (next == now) return;

    // When views come, go or move, the others keep the size that is seen, so the sizes are written down first.
    // Any other change leaves them alone: a small window may only have squeezed them for a while.
    if (! room.isEmpty() && ! layout::hasSameGroups (next.main, now.main))
    {
        next = now;
        layout::settle (next, room);
        edit (next);
    }
    set (std::move (next), shouldGlide);
    keep();
}

/** A change after which a view can be seen, also in a small window. */
void Views::bring (View v, const std::function<void (layout::Layout&)>& edit)
{
    if (! has (v)) return;
    change ([&] (layout::Layout& l)
    {
        edit (l);
        if (! l.maximized && l.isOpen (v)) layout::ask (l, v, room);
    });
}

void Views::open (View v)                       { bring (v, [=] (auto& l) { l.open (v); }); }
void Views::maximize (View v, bool should)      { bring (v, [=] (auto& l) { l.maximize (v, should); }); }
void Views::close (View v)                      { change ([=] (auto& l) { l.close (v); }); }
void Views::fold (View v)                       { change ([=] (auto& l) { l.fold (v); }); }
void Views::move (View v, const layout::Place& p, bool wholeGroup)      { bring (v, [&] (auto& l) { l.move (v, p, wholeGroup); }); }

void Views::detach (View v, juce::Rectangle<int> bounds)
{
    if (! canDetach (v)) return;
    change ([=] (auto& l) { l.detach (v); if (! bounds.isEmpty()) l.window (v).bounds = bounds; });
}

juce::Rectangle<int> Views::windowBounds (View v) const
{
    for (auto& w : now.windows) if (w.view == v) return w.bounds;
    return {};
}

void Views::setWindowBounds (View v, juce::Rectangle<int> bounds)
{
    now.window (v).bounds = bounds;
    keep();
}

//==============================================================================
void Views::choose (const juce::String& name)
{
    auto l = layouts.find (name, room);
    if (! l) return;
    for (auto& w : now.windows)                         // each window still comes back to its place
        if (std::none_of (l->windows.begin(), l->windows.end(), [&] (auto& other) { return other.view == w.view; })) l->windows.push_back ({ w.view, w.bounds });
    layouts.setChosen (name);
    set (*l, true);
    keep();
}

void Views::saveAs (const juce::String& name)
{
    auto l = now;
    layout::settle (l, room);
    l.maximized.reset();
    l.asked.reset();
    layouts.save (name, l);
    layouts.setChosen (name);
}
}
