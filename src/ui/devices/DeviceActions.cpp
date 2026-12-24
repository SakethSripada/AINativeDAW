#include "DeviceActions.h"
#include "commands/PluginCommands.h"
#include "commands/PresetCommands.h"
#include "commands/PrintNotesCommand.h"
#include "devices/Catalog.h"
#include "library/Presets.h"
#include "model/PluginOutput.h"
#include "plugins/PluginPresets.h"
#include "ui/support/Actions.h"
#include "ui/support/Prompt.h"
#include "ui/theme/Icons.h"

namespace daw::ui
{
void addDevice (Workspace& w, int channel, const commands::DeviceTypeId& type, int after)
{
    commands::DeviceAdd::Args args { { channelRef (channel) }, type, {} };
    if (after != 0) args.after = DeviceRef { after };
    const auto added = w.perform<commands::DeviceAdd> (args);
    if (! added) return;
    const auto* d = w.scene.device (added->number);
    const bool isPlayed = d != nullptr && d->isInstrument;
    w.open ({ .view = isPlayed ? w.viewFor (channel) : View::sound, .track = channel, .device = added->number });
}

void placeDevice (Workspace& w, int device, int channel, int index, bool shouldCopy)
{
    const auto& chain = w.scene.devicesOn (channel);
    int after = 0;

    for (int i = juce::jmin (index, (int) chain.size()) - 1; i >= 0 && after == 0; --i)
        if (shouldCopy || chain[(std::size_t) i].number != device) after = chain[(std::size_t) i].number;

    // Dropped where it was.
    if (! shouldCopy && w.scene.channelOf (device) == channel)
    {
        int before = 0;
        for (auto& d : chain)
        {
            if (d.number == device) break;
            before = d.number;
        }

        if (before == after) return;
    }

    if (shouldCopy)
    {
        const auto place = after != 0 ? "after=" + toJuce (Ref (DeviceRef { after }).toString()) : "on=" + toJuce (channelRef (channel).toString());
        const auto done = w.run ("Copy device", "copy = device.copy(" + toJuce (deviceRef (device).toString()) + ", on=" + toJuce (channelRef (channel).toString()) + ")\n"
                                                "device.move(copy, " + place + ")");
        if (! done) return;
        w.selectTrack (channel);
        if (const auto made = done->bindings.find ("copy"); made != done->bindings.end()) w.selection.setDevice (made->second.number);
        return;
    }

    commands::DeviceMove::Args args { DeviceRef { device }, {}, {} };
    if (after != 0) args.after = DeviceRef { after }; else args.on = commands::ChannelRef { channelRef (channel) };
    if (! w.perform<commands::DeviceMove> (args)) return;
    if (w.selection.track() != channel) w.selectTrack (channel);
    w.selection.setDevice (device);
}

void copyDevice (Workspace& w, int device)
{
    if (const auto copy = w.perform<commands::DeviceCopy> ({ DeviceRef { device }, {} })) w.selection.setDevice (copy->number);
}

void deleteDevice (Workspace& w, int device)
{
    const auto& chain = w.scene.devicesOn (w.scene.channelOf (device));
    int next = 0;

    for (std::size_t i = 0; i < chain.size(); ++i)
        if (chain[i].number == device) next = i + 1 < chain.size() ? chain[i + 1].number : i > 0 ? chain[i - 1].number : 0;

    if (w.perform<commands::DeviceDelete> ({ { DeviceRef { device } } })) w.selection.setDevice (next);
}

void toggleDevice (Workspace& w, int device)
{
    if (const auto* d = w.scene.device (device)) w.setProperty (deviceRef (device), "active", d->isActive ? "off" : "on");
}

void openDevice (Workspace& w, int device)
{
    const auto* d = w.scene.device (device);
    if (d == nullptr) return;

    // There is no window without a screen, and none for what couldn't be loaded.
    if (! d->isBroken && ! juce::Desktop::getInstance().getDisplays().displays.isEmpty())
    {
        auto* plugin = w.session.project().device (device);
        if (plugin == nullptr) return;
        plugin->showWindowExplicitly();
        auto* window = plugin->windowState->pluginWindow.get();
        if (window == nullptr) return w.report (Error { plugin->getName().toStdString() + " has no window of its own" });
        window->toFront (true);
    }
    else
    {
        w.open ({ .view = View::sound, .track = w.scene.channelOf (device), .device = device });
    }
}

namespace
{
/** The outputs of a plugin behind the main one. Those that have a track are ticked and lead to it, others get one. */
juce::PopupMenu outputMenu (Workspace& w, int device, const te::ExternalPlugin& plugin)
{
    juce::PopupMenu menu;
    const auto list = outputs::of (plugin);
    const auto taken = outputs::takenFrom (plugin);

    for (int i = 1; i < (int) list.size(); ++i)
    {
        const auto place = std::find_if (taken.begin(), taken.end(), [=] (auto* o) { return o->bus() == i; });
        const int track = place != taken.end() ? Project::numberOf ((*place)->getOwnerTrack()->state) : 0;
        juce::PopupMenu::Item item (toJuce (list[(std::size_t) i].name));
        item.isTicked = track != 0;
        item.action = [&w, device, i, track]
        {
            if (track != 0) return w.selectTrack (track);
            if (const auto made = w.perform<commands::DeviceOutput> ({ DeviceRef { device }, std::to_string (i + 1), {} }, "Give an output a track")) w.selectTrack (made->number);
        };
        menu.addItem (std::move (item));
    }

    return menu;
}

/** What was saved for it, then its programs. */
juce::PopupMenu pluginPresetMenu (Workspace& w, int device, const te::ExternalPlugin& plugin)
{
    constexpr int mostInColumn = 40;
    juce::PopupMenu menu;
    int count = 0;

    for (auto& preset : plugins::presetsOf (plugin))
    {
        if (++count % mostInColumn == 0) menu.addColumnBreak();
        menu.addItem (preset.name, [&w, device, name = preset.name] { w.perform<commands::PluginPresetLoad> ({ DeviceRef { device }, name.toStdString() }, "Load " + name); });
    }

    if (count == 0) menu.addItem ("None to choose from here", false, false, nullptr);
    return menu;
}

juce::PopupMenu listenMenu (Workspace& w, int device)
{
    juce::PopupMenu menu;
    const auto* d = w.scene.device (device);
    if (d == nullptr) return menu;
    const int own = w.scene.channelOf (device);
    menu.addItem ("None", true, d->listensTo == 0, [&w, device] { w.setProperty (deviceRef (device), "sidechain", "none"); });
    menu.addSeparator();

    for (auto& t : w.scene.trackList())
        if (t.number != own)
            menu.addItem (juce::String::repeatedString ("   ", t.depth) + t.name, true, d->listensTo == t.number,
                          [&w, device, source = toJuce (trackRef (t.number).toString())] { w.setProperty (deviceRef (device), "sidechain", source); });
    return menu;
}
}

void showListenMenu (Workspace& w, int device)
{
    listenMenu (w, device).showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (180).withStandardItemHeight (24));
}

void askToSavePluginPreset (Workspace& w, int device, juce::Component& owner)
{
    askForText (owner, "Name of the preset", {}, [&w, device] (juce::String name)
    {
        if (w.perform<commands::PluginPresetSave> ({ DeviceRef { device }, name.toStdString() }, "Save preset " + name) && w.onDone) w.onDone ("Saved the preset " + name);
    });
}

void showPluginPresets (Workspace& w, int device, juce::Component& owner)
{
    const auto* plugin = dynamic_cast<te::ExternalPlugin*> (w.session.project().device (device));
    if (plugin == nullptr) return;
    auto menu = pluginPresetMenu (w, device, *plugin);
    menu.addSeparator();
    menu.addItem ("Save preset...", [&w, device, safe = juce::Component::SafePointer (&owner)] { if (safe != nullptr) askToSavePluginPreset (w, device, *safe); });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (owner).withMinimumWidth (180).withStandardItemHeight (24));
}

void showDeviceMenu (Workspace& w, int device, juce::Component* owner)
{
    const auto* d = w.scene.device (device);
    if (d == nullptr) return;
    juce::PopupMenu menu;

    const auto add = [&] (const char* text, Icon icon, juce::String shortcut, std::function<void()> run)
    {
        juce::PopupMenu::Item item (text);
        item.shortcutKeyDescription = shortcut;
        if (icon != Icon::none) item.image = iconDrawable (icon, color::text2);
        item.action = std::move (run);
        menu.addItem (std::move (item));
    };

    if (d->hasWindow) add ("Open window", Icon::openWindow, {}, [&w, device] { openDevice (w, device); });
    add (d->isActive ? "Turn off" : "Turn on", Icon::power, {}, [&w, device] { toggleDevice (w, device); });
    if (d->canListen) menu.addSubMenu ("Sidechain", listenMenu (w, device));
    if (const auto* type = devices::findType (d->type); type != nullptr && type->create()->changesNotes())
        add ("Write into patterns", Icon::none, {}, [&w, device] { w.perform<commands::DevicePrintNotes> ({ DeviceRef { device } }); });

    if (const auto* plugin = dynamic_cast<te::ExternalPlugin*> (w.session.project().device (device)); plugin != nullptr && ! d->isBroken)
    {
        menu.addSubMenu ("Presets", pluginPresetMenu (w, device, *plugin));
        if (owner != nullptr) add ("Save preset...", Icon::none, {}, [&w, device, safe = juce::Component::SafePointer (owner)] { if (safe != nullptr) askToSavePluginPreset (w, device, *safe); });
        if (outputs::of (*plugin).size() > 1 && w.scene.channelOf (device) != masterChannel) menu.addSubMenu ("Outputs", outputMenu (w, device, *plugin));
    }

    menu.addSeparator();
    add ("Duplicate", Icon::copy, shortcutText (Action::duplicate), [&w, device] { copyDevice (w, device); });
    add ("Delete", Icon::bin, shortcutText (Action::remove), [&w, device] { deleteDevice (w, device); });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (180).withStandardItemHeight (24));
}

void savePreset (Workspace& w, int device, const juce::String& name, std::function<void()> onFailed)
{
    // Whoever saves a sound means all of it, also the note effects before the instrument.
    if (auto* plugin = w.session.project().device (device); plugin != nullptr && plugin->isSynth())
        device = commands::devicesOfPreset (w.session.project(), { device }).front().number;
    const auto* d = w.scene.device (device);
    if (d == nullptr) return;
    const auto save = [safe = juce::WeakReference (&w), device, name, onFailed = std::move (onFailed)]
    {
        if (safe == nullptr) return;
        if (! safe->perform<commands::PresetSave> ({ { DeviceRef { device } }, name.toStdString() }, "Save preset " + name)) { if (onFailed) onFailed(); }
        else if (safe->onDone) safe->onDone ("Saved the preset " + name);
    };

    const auto all = presets::all();
    const bool isTaken = std::any_of (all.begin(), all.end(), [&] (auto& p) { return p.device == d->type && ! p.isFactory && toJuce (p.name).equalsIgnoreCase (name); });
    if (! isTaken) return save();

    // Undo doesn't bring a preset back, so this asks first.
    const auto options = juce::MessageBoxOptions()
        .withIconType (juce::MessageBoxIconType::NoIcon)
        .withTitle ("Replace the preset " + name + "?")
        .withMessage ("Its settings will be lost.")
        .withButton ("Replace", 1)
        .withButton ("Cancel", 0);
    juce::AlertWindow::showAsync (options, [save] (int button) { if (button == 1) save(); });
}

void askToSavePreset (Workspace& w, int device, juce::Component& owner, const juce::String& name)
{
    askForText (owner, "Name of the preset", name, [&w, device, safe = juce::Component::SafePointer (&owner)] (juce::String typed)
    {
        savePreset (w, device, typed, [&w, device, safe, typed]
        {
            // Once the box that is open now has gone.
            juce::MessageManager::callAsync ([&w, device, safe, typed] { if (safe != nullptr) askToSavePreset (w, device, *safe, typed); });
        });
    });
}

juce::String displayName (const DeviceItem& d)      { return d.isBroken ? "[" + d.name + "]" : d.name; }
}
