#include "LayoutMenu.h"
#include "ui/shell/layout/DropTarget.h"
#include "ui/support/Prompt.h"
#include "ui/support/WindowServices.h"

namespace daw::ui::layoutmenu
{
using layout::Place;
using layout::Side;

namespace
{
/** A row that moves the view, dimmed where that would change nothing or leave no room. */
void addMove (juce::PopupMenu& menu, Views& views, View v, const juce::String& name, const Place& place)
{
    const auto target = layout::targetFor (views.layout(), v, false, views.area(), place);
    menu.addItem (name, target.has_value(), false, [&views, v, place = target ? target->place : place] { views.move (v, place, false); });
}
}

Place usualPlace (const Views& views, View v)
{
    const auto usual = layout::Layout::usual (views.area());
    auto home = usual.placeOf (v);
    if (home.kind != Place::Kind::tab || (home.anchor && views.isOpen (*home.anchor))) return home;

    if (const auto* mates = usual.group (v))
        for (auto mate : mates->views)
            if (mate != v && views.isOpen (mate)) return { Place::Kind::tab, mate };

    const auto& info = layout::infoOf (v);
    return { Place::Kind::edge, {}, info.home, -1, info.home == Side::bottom ? layout::usualHeight (views.area()) : info.usualWidth };
}

juce::PopupMenu forView (Views& views, View v)
{
    juce::PopupMenu menu;
    const auto& l = views.layout();
    const bool isMaximized = views.isMaximized();
    if (views.isInWindow (v))
    {
        menu.addItem ("Dock", [&views, v] { views.dock (v); });
        menu.addItem ("Close", [&views, v] { views.close (v); });
        return menu;
    }

    const auto* group = l.group (v);
    if (group == nullptr) return menu;
    menu.addItem ("Open in its own window", views.canDetach (v), false, [&views, v] { views.detach (v); });
    menu.addSeparator();

    static constexpr std::pair<const char*, Side> sides[] { { "Move to the left", Side::left }, { "Move to the right", Side::right },
                                                            { "Move to the top", Side::top }, { "Move to the bottom", Side::bottom } };
    for (auto& [name, side] : sides) addMove (menu, views, v, name, { Place::Kind::edge, {}, side });

    juce::PopupMenu others;
    layout::visitGroups (l.main, [&] (const layout::Node& g) { if (! g.contains (v)) addMove (others, views, v, views.title (g.front()), { Place::Kind::tab, g.front() }); });
    menu.addSubMenu ("Tab with", others, others.containsAnyActiveItems());
    addMove (menu, views, v, "Put back", usualPlace (views, v));

    menu.addSeparator();
    menu.addItem (isMaximized ? "Restore" : "Maximize", [&views, v, isMaximized] { views.maximize (v, ! isMaximized); });
    if (const auto* shown = views.solved().groupOf (views.root(), v); shown != nullptr && shown->isFolded) menu.addItem ("Unfold", [&views, v] { views.open (v); });
    else if (! group->contains (View::song)) menu.addItem ("Fold", ! isMaximized && l.canFold (v), false, [&views, v] { views.fold (v); });
    menu.addItem ("Close", l.openViews().size() > 1, false, [&views, v] { views.close (v); });
    return menu;
}

juce::PopupMenu forLayouts (Views& views, juce::Component& owner)
{
    juce::PopupMenu menu;
    auto& kept = views.kept();
    const auto chosen = kept.chosen();
    const auto add = [&] (const juce::String& name) { menu.addItem (name, true, name == chosen, [&views, name] { views.choose (name); }); };

    for (auto& name : Layouts::builtIn()) add (name);
    menu.addSeparator();
    for (auto& name : kept.own()) add (name);
    menu.addSeparator();

    menu.addItem ("Save as...", [&views, safe = juce::Component::SafePointer (&owner)]
    {
        if (safe == nullptr) return;
        askForText (*safe, "Name of the layout", {}, [&views, safe] (juce::String typed)
        {
            const auto name = typed.trim();
            if (name.isEmpty()) return;
            if (Layouts::builtIn().contains (name)) return servicesOf (*safe).hint (name + " comes with the program. Choose another name", true);
            views.saveAs (name);
        });
    });

    if (kept.own().contains (chosen))
    {
        menu.addItem ("Update " + chosen, [&views, chosen] { views.saveAs (chosen); });
        menu.addItem ("Delete " + chosen, [&views, chosen] { views.kept().remove (chosen); });
    }

    menu.addSeparator();
    menu.addItem ("Reset", [&views] { views.reset(); });
    return menu;
}
}
