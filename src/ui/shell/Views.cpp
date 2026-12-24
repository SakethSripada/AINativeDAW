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
    return std::any_of (shown.groups.begin(), shown.groups.end(), [=] (auto& g) { return g.front == v && ! g.isFolded; });
}

std::vector<View> Views::inFront() const
{
    std::vector<View> list;
    for (auto& g : shown.groups) if (! g.isFolded) list.push_back (g.front);
    return list;
}

void Views::solve()
{
    tree = now.maximized ? *now.group (*now.maximized) : now.main;
    tree.isFolded = false;
    shown = layout::solve (tree, room);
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

/** What isn't part of a change keeps the size that is seen, so the sizes are written down first. */
void Views::change (const std::function<void (layout::Layout&)>& edit, bool shouldGlide)
{
    auto next = now;
    if (! room.isEmpty()) layout::settle (next.main, room);
    const auto before = next;
    edit (next);
    if (next == before) return;
    set (std::move (next), shouldGlide);
    keep();
}

void Views::open (View v)
{
    if (! has (v)) return;

    change ([&] (layout::Layout& l)
    {
        l.open (v);
        if (l.maximized) return;

        // In a small window others make room for what was asked for, those first that matter least.
        for (int i = numViews; --i > 0;)
        {
            const auto solved = layout::solve (l.main, room);
            const auto* place = solved.groupOf (l.main, v);
            if (place == nullptr || ! place->isFolded) return;
            if (const auto* g = l.group ((View) i); g != nullptr && ! g->isFolded && ! g->contains (v) && ! g->contains (View::song)) l.fold ((View) i, true);
        }
    });
}

void Views::close (View v)                      { change ([=] (auto& l) { l.close (v); }); }
void Views::fold (View v, bool should)          { change ([=] (auto& l) { l.fold (v, should); }); }
void Views::maximize (View v, bool should)      { if (has (v)) change ([=] (auto& l) { l.maximize (v, should); }); }
void Views::move (View v, const layout::Place& p, bool wholeGroup)      { if (has (v)) change ([&] (auto& l) { l.move (v, p, wholeGroup); }); }

//==============================================================================
void Views::choose (const juce::String& name)
{
    const auto l = layouts.find (name, room);
    if (! l) return;
    layouts.setChosen (name);
    set (*l, true);
    keep();
}

void Views::saveAs (const juce::String& name)
{
    auto l = now;
    layout::settle (l.main, room);
    l.maximized.reset();
    layouts.save (name, l);
    layouts.setChosen (name);
}
}
