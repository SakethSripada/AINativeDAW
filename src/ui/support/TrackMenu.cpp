#include "TrackMenu.h"
#include "commands/TrackCommands.h"
#include "ui/support/Actions.h"
#include "ui/theme/Icons.h"
#include "ui/theme/TrackColours.h"

namespace daw::ui
{
void showTrackMenu (Workspace& workspace, int number, std::function<void()> rename)
{
    const auto* t = workspace.scene.track (number);
    if (t == nullptr) return;

    juce::PopupMenu colours;

    for (auto& c : trackPalette())
    {
        auto swatch = std::make_unique<juce::DrawableRectangle>();
        swatch->setRectangle (juce::Rectangle<float> (1.0f, 1.0f, 12.0f, 12.0f));
        swatch->setFill (c.colour);
        juce::PopupMenu::Item item (c.name);
        item.image = std::move (swatch);
        item.action = [&workspace, number, hex = "#" + c.colour.toDisplayString (false)] { workspace.setProperty (trackRef (number), "colour", hex); };
        colours.addItem (std::move (item));
    }

    juce::PopupMenu menu;
    const auto add = [&] (const char* text, Action a, Icon icon, std::function<void()> run)
    {
        juce::PopupMenu::Item item (text);
        item.shortcutKeyDescription = shortcutText (a);
        if (icon != Icon::none) item.image = iconDrawable (icon, colour::text2);
        item.action = std::move (run);
        menu.addItem (std::move (item));
    };

    add ("Rename", Action::renameTrack, Icon::pencil, std::move (rename));
    menu.addSubMenu ("Colour", colours);
    add ("Duplicate", Action::duplicateTrack, Icon::copy, [&workspace, number] { workspace.perform<commands::TrackCopy> ({ TrackRef { number }, {} }); });
    if (! t->isGroup) add ("Group", Action::groupTracks, Icon::folder, [&workspace, number] { workspace.perform<commands::TrackGroup> ({ "Group", std::vector { TrackRef { number } } }); });
    menu.addSeparator();
    add ("Delete", Action::deleteTrack, Icon::bin, [&workspace, number] { workspace.perform<commands::TrackDelete> ({ { TrackRef { number } } }); });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (200).withStandardItemHeight (24));
}
}
