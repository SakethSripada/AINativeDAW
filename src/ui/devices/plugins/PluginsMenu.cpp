#include "PluginsMenu.h"
#include "commands/PluginCommands.h"
#include "devices/Catalog.h"
#include "plugins/PluginLibrary.h"
#include "ui/devices/DeviceActions.h"
#include "ui/devices/plugins/PluginSearchMenu.h"
#include "ui/library/Adding.h"
#include "ui/library/Placing.h"
#include "ui/library/Scripts.h"

namespace daw::ui
{
namespace
{
/** Rows under names, which are in the order in which they first come. */
class Sorted
{
public:
    using Rows = std::vector<std::pair<juce::String, std::function<void()>>>;

    void add (const juce::String& name, const juce::String& row, std::function<void()> run)
    {
        auto place = std::find_if (groups.begin(), groups.end(), [&] (auto& g) { return g.first == name; });
        if (place == groups.end()) place = groups.insert (place, { name, {} });
        place->second.emplace_back (row, std::move (run));
    }

    /** All in one menu, for few of them. */
    juce::PopupMenu withHeadings() const
    {
        juce::PopupMenu all;
        for (auto& [name, rows] : groups)
        {
            all.addSectionHeader (name);
            for (auto& [row, run] : rows) all.addItem (row, run);
        }
        return all;
    }

    juce::PopupMenu withSubmenus() const
    {
        juce::PopupMenu all;
        for (auto& [name, rows] : groups)
        {
            juce::PopupMenu menu;
            for (auto& [row, run] : rows) menu.addItem (row, run);
            all.addSubMenu (name, menu);
        }
        return all;
    }

private:
    std::vector<std::pair<juce::String, Rows>> groups;
};

/** Whether each device that comes with the application is an instrument. To ask, one has to be made. */
const std::vector<std::pair<const devices::DeviceType*, bool>>& builtIn()
{
    static const auto all = []
    {
        std::vector<std::pair<const devices::DeviceType*, bool>> list;
        for (auto& type : devices::catalog()) list.emplace_back (&type, type.create()->isInstrument());
        return list;
    }();
    return all;
}

void addInstrument (Workspace& w, const devices::DeviceType& type)
{
    const auto name = toJuce (std::string (type.name));
    const int above = placing::aboveNew (w, w.selection.track());
    adding::run (w, "Add " + name, "track1 = track.add(" + scripts::quoted (name) + (above > 0 ? ", after=" + scripts::nameOf (above) : juce::String()) + ")\n"
                                   "device.add(track1, " + toJuce (std::string (type.id)) + ")\n", adding::Then::openWindow);
}

void addPlugin (Workspace& w, const library::SoundEntry& entry, bool isInstrument)
{
    const auto item = LibraryItem::of (entry);
    const auto script = isInstrument ? scripts::newTrack (item, { .after = juce::jmax (0, placing::aboveNew (w, w.selection.track())) })
                                     : scripts::addEffect (item, w.selection.track());
    adding::run (w, "Add " + item.name, script, adding::Then::openWindow);
}

/** What the song uses, by track. */
juce::PopupMenu openMenu (Workspace& w)
{
    juce::PopupMenu menu;
    const auto addThoseOn = [&] (int channel, const juce::String& name)
    {
        bool hasTitle = false;
        for (auto& d : w.scene.devicesOn (channel))
        {
            if (! d.hasWindow || d.isBroken) continue;
            if (! std::exchange (hasTitle, true)) menu.addSectionHeader (name);
            menu.addItem (displayName (d), [&w, number = d.number] { openDevice (w, number); });
        }
    };

    for (auto& t : w.scene.trackList()) addThoseOn (t.number, t.name);
    addThoseOn (masterChannel, "Master");
    return menu;
}
}

juce::PopupMenu pluginsMenu (Workspace& w, WindowServices& window)
{
    const int current = w.selection.track();
    const auto* track = w.scene.track (current);
    const bool hasPlace = track != nullptr || current == masterChannel;
    const auto place = hasPlace ? " (on " + (track != nullptr ? track->name : juce::String ("Master")) + ")" : juce::String();

    Sorted instruments, effects, pluginInstruments, pluginEffects;
    for (auto [type, isInstrument] : builtIn())
        (isInstrument ? instruments : effects).add (toJuce (std::string (type->category)), toJuce (std::string (type->name)), [&w, type = type, isInstrument = isInstrument]
        {
            if (isInstrument) addInstrument (w, *type); else addDevice (w, w.selection.track(), { std::string (type->id) });
        });

    auto& library = plugins::PluginLibrary::of (w.session.project().edit().engine);
    bool hasInstruments = false, hasEffects = false;
    for (auto& entry : commands::pluginSounds (w.session.project().edit().engine))
    {
        const bool isInstrument = entry.kind != library::effectKind;
        (isInstrument ? hasInstruments : hasEffects) = true;
        (isInstrument ? pluginInstruments : pluginEffects).add (entry.words.empty() || entry.words.front().empty() ? juce::String ("Other") : toJuce (entry.words.front()),
                                                             toJuce (entry.name), [&w, entry, isInstrument] { addPlugin (w, entry, isInstrument); });
    }

    juce::PopupMenu menu;
    menu.addSectionHeader ("Add");
    menu.addSubMenu ("Instrument (new track)", instruments.withHeadings());
    menu.addSubMenu ("Effect" + place, effects.withSubmenus(), hasPlace);
    if (hasInstruments) menu.addSubMenu ("Installed instrument (new track)", pluginInstruments.withSubmenus());
    if (hasEffects)     menu.addSubMenu ("Installed effect" + place, pluginEffects.withSubmenus(), hasPlace);
    if (! hasInstruments && ! hasEffects) menu.addItem (library.isScanning() ? pluginStatus (w) : juce::String ("No installed plugins found yet"), false, false, nullptr);
    menu.addItem ("Browse all sounds and instruments...", [&window] { window.pick ({}); });

    menu.addSeparator();
    const auto inSong = openMenu (w);
    menu.addSubMenu ("Open from this song", inSong, inSong.getNumItems() > 0);

    menu.addSeparator();
    menu.addSubMenu ("Find installed plugins", pluginSearchMenu (w));
    return menu;
}
}
