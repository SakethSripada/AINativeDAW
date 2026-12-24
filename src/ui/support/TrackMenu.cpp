#include "TrackMenu.h"
#include "commands/Properties.h"
#include "commands/RenderCommands.h"
#include "commands/TrackCommands.h"
#include "ui/support/Actions.h"
#include "ui/support/Prompt.h"
#include "ui/theme/Icons.h"
#include "ui/theme/TrackColors.h"

namespace daw::ui
{
namespace
{
juce::PopupMenu sourceMenu (Workspace& workspace, int number)
{
    auto& recording = workspace.recording;
    const auto source = recording.sourceOf (number);
    const auto inputs = recording.audioInputs();
    juce::PopupMenu menu;
    menu.addItem ("Keyboards", true, recording.isArmed (number) && source.isEmpty(), [&recording, number] { recording.setSource (number, {}); });

    for (auto& input : inputs)
        menu.addItem (input.name, true, source == input.id, [&recording, number, id = input.id] { recording.setSource (number, id); });

    // Opening them is left until it's asked for, as the system may ask about the microphone.
    if (inputs.empty())
        menu.addItem ("Microphone or line in", [&recording, number] { if (recording.openAudioInputs()) recording.setSource (number, recording.audioInputs().front().id); });

    menu.addSeparator();
    menu.addItem ("Hear the input while recording", true, recording.isMonitoring(), [&recording] { recording.setMonitoring (! recording.isMonitoring()); });
    return menu;
}
}

namespace
{
/** Playing the track from a recording of itself, and turning it into one. */
void addSoundActions (juce::PopupMenu& menu, Workspace& workspace, const TrackItem& t)
{
    const auto& project = workspace.session.project();
    const auto frozen = commands::findProperty (project, trackRef (t.number), "frozen");
    const bool isFrozen = frozen && frozen->get (project, trackRef (t.number)) == "on";
    const auto busy = [] (auto&& work) { juce::MouseCursor::showWaitCursor(); work(); juce::MouseCursor::hideWaitCursor(); };

    if (! t.isGroup)
        menu.addItem (isFrozen ? "Unfreeze" : "Freeze", [&workspace, busy, number = t.number, isFrozen] { busy ([&] { workspace.setProperty (trackRef (number), "frozen", isFrozen ? "off" : "on"); }); });
    menu.addItem ("Render to a new track", [&workspace, busy, number = t.number] { busy ([&] { workspace.perform<commands::TrackRender> ({ { TrackRef { number } }, {}, {} }, "Render track"); }); });
}
}

juce::PopupMenu automationMenu (Workspace& workspace, int channel)
{
    const auto choices = automationChoices (workspace.session.project(), channel);
    juce::PopupMenu menu;

    const auto add = [&] (juce::PopupMenu& to, const AutomationChoices::Choice& c)
    {
        to.addItem (c.name, true, workspace.scene.curve (c.key) != nullptr, [&workspace, key = c.key] { if (workspace.onShowAutomation) workspace.onShowAutomation (key); });
    };

    for (auto& c : choices.channel) add (menu, c);
    if (! choices.devices.empty()) menu.addSeparator();

    for (auto& device : choices.devices)
    {
        juce::PopupMenu values;
        for (auto& c : device.values) add (values, c);
        menu.addSubMenu (device.name, values);
    }

    return menu;
}

void askForTrackName (Workspace& workspace, juce::Component& owner, int number)
{
    if (const auto* t = workspace.scene.track (number))
        askForText (owner, "Rename track", t->name, [&workspace, number] (juce::String name) { workspace.setProperty (trackRef (number), "name", name); });
}

void showSourceMenu (Workspace& workspace, int number)
{
    sourceMenu (workspace, number).showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (220).withStandardItemHeight (24));
}

void showTrackMenu (Workspace& workspace, int number, std::function<void()> rename)
{
    const auto* t = workspace.scene.track (number);
    if (t == nullptr) return;

    juce::PopupMenu colors;

    for (auto& c : trackPalette())
    {
        auto swatch = std::make_unique<juce::DrawableRectangle>();
        swatch->setRectangle (juce::Rectangle<float> (1.0f, 1.0f, 12.0f, 12.0f));
        swatch->setFill (c.color);
        juce::PopupMenu::Item item (c.name);
        item.image = std::move (swatch);
        item.action = [&workspace, number, hex = "#" + c.color.toDisplayString (false)] { workspace.setProperty (trackRef (number), "color", hex); };
        colors.addItem (std::move (item));
    }

    juce::PopupMenu menu;
    const auto add = [&] (const char* text, Action a, Icon icon, std::function<void()> run)
    {
        juce::PopupMenu::Item item (text);
        item.shortcutKeyDescription = shortcutText (a);
        if (icon != Icon::none) item.image = iconDrawable (icon, color::text2);
        item.action = std::move (run);
        menu.addItem (std::move (item));
    };

    add ("Rename", Action::renameTrack, Icon::pencil, std::move (rename));
    menu.addSubMenu ("Color", colors);
    add ("Duplicate", Action::duplicateTrack, Icon::copy, [&workspace, number] { workspace.perform<commands::TrackCopy> ({ TrackRef { number }, {} }); });
    if (! t->isGroup) add ("Group", Action::groupTracks, Icon::folder, [&workspace, number] { workspace.perform<commands::TrackGroup> ({ "Group", std::vector { TrackRef { number } } }); });
    menu.addSubMenu ("Automate", automationMenu (workspace, number));
    if (! t->isGroup) menu.addSubMenu ("Record from", sourceMenu (workspace, number));
    addSoundActions (menu, workspace, *t);
    menu.addSeparator();
    add ("Delete", Action::deleteTrack, Icon::bin, [&workspace, number] { workspace.perform<commands::TrackDelete> ({ { TrackRef { number } } }); });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (200).withStandardItemHeight (24));
}
}
