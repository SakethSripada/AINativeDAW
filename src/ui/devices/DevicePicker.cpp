#include "DevicePicker.h"
#include "commands/PluginLibraryCommands.h"
#include "devices/Catalog.h"
#include "plugins/PluginLibrary.h"
#include "ui/controls/Button.h"
#include "ui/controls/SearchField.h"
#include "ui/devices/DeviceActions.h"
#include "ui/devices/plugins/PluginSearchMenu.h"
#include "ui/support/Pane.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
struct Entry
{
    juce::String name, detail;
    commands::DeviceTypeId type;
    juce::String category {}, searchWords {};
    bool isHeading = false;
};

/** One line: what is being examined, or what there is. */
juce::String statusOf (const plugins::PluginLibrary& library)
{
    if (library.isScanning())
    {
        const auto now = library.progress();
        return juce::String (juce::roundToInt (now.done * 100.0f)) + "% " + juce::File::createFileWithoutCheckingPath (now.current).getFileNameWithoutExtension();
    }

    const auto count = library.installed().size(), blocked = library.blocked().size();
    const auto found = count == 0 ? juce::String ("No plugins found yet") : juce::String (count) + (count == 1 ? " plugin" : " plugins");
    return blocked == 0 ? found : found + ", " + juce::String (blocked) + " blocked";
}

class Picker final : public juce::Component, private juce::ListBoxModel, private juce::ChangeListener
{
public:
    Picker (Workspace& w, int channelToUse, int deviceBefore, Pane* openedFrom) : workspace (w), channel (channelToUse), after (deviceBefore), pane (openedFrom)
    {
        const auto* track = workspace.scene.track (channel);
        takesInstruments = track != nullptr && ! track->isGroup;

        search.onTextChange = [this] { filter(); };
        search.onReturnKey = [this] { choose (list.getSelectedRow()); };
        search.onEscapeKey = [this] { close(); };
        search.addKeyListener (&keys);

        list.setRowHeight (rowHeight);
        list.setColour (juce::ListBox::backgroundColourId, color::menu);
        list.setWantsKeyboardFocus (false);
        list.setMouseMoveSelectsRows (true);
        list.setTitle ("Devices");

        scan.onClick = [this] { library.startScan ({}); };
        more.onClick = [this] { showPluginSearchMenu (workspace, more); };
        for (auto* c : std::initializer_list<juce::Component*> { &search, &list, &scan, &more }) addAndMakeVisible (c);
        library.addChangeListener (this);
        read();
        setSize (300, 380);
    }

    ~Picker() override
    {
        library.removeChangeListener (this);

        // The keyboard goes back to where the list was opened, once the box around it is gone.
        juce::MessageManager::callAsync ([safe = pane] { if (safe != nullptr && safe->isShowing()) safe->grabKeyboardFocus(); });
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (6);
        search.setBounds (area.removeFromTop (size::controlHeight));
        status = area.removeFromBottom (size::controlHeight);
        more.setBounds (status.removeFromRight (size::controlHeight));
        scan.setBounds (status.removeFromRight (scan.idealWidth()));
        area.removeFromTop (6);
        area.removeFromBottom (6);
        list.setBounds (area);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (color::text2);
        drawText (g, statusOf (library), TextStyle::small, status.withTrimmedLeft (4).withTrimmedRight (6));
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (! shown.empty()) return;
        g.setColour (color::text3);
        drawText (g, "Nothing has that name", TextStyle::body, list.getBounds().withHeight (60), juce::Justification::centred);
    }

    void visibilityChanged() override       { search.grabKeyboardFocus(); }
    void parentHierarchyChanged() override  { search.grabKeyboardFocus(); }

private:
    static constexpr int rowHeight = 24;

    /** Up and down move through the list while the search field keeps the keyboard. */
    struct Keys final : public juce::KeyListener
    {
        explicit Keys (Picker& p) : picker (p) {}

        bool keyPressed (const juce::KeyPress& key, juce::Component*) override
        {
            if (key != juce::KeyPress::upKey && key != juce::KeyPress::downKey) return false;
            picker.step (key == juce::KeyPress::upKey ? -1 : 1);
            return true;
        }

        Picker& picker;
    };

    Workspace& workspace;
    plugins::PluginLibrary& library { plugins::PluginLibrary::of (workspace.session.project().edit().engine) };
    const int channel, after;
    const juce::Component::SafePointer<Pane> pane;
    bool takesInstruments = false;
    std::vector<Entry> all, shown;
    juce::Rectangle<int> status;
    Keys keys { *this };
    SearchField search { "Search devices and plugins", "Search devices and plugins" };
    juce::ListBox list { {}, this };
    Button scan { "Look for new plugins", Icon::none, "Find plugins", Button::Face::solid };
    Button more { "Folders and blocked plugins", Icon::ellipsis };

    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        if (! library.isScanning()) read();
        scan.setEnabled (! library.isScanning());
        repaint();
    }

    void read()
    {
        all.clear();
        std::vector<Entry> instruments, effects, plugins;

        for (auto& type : devices::catalog())
        {
            const bool isInstrument = type.create()->isInstrument();
            Entry entry { toJuce (std::string (type.name)), {}, { std::string (type.id), {} }, toJuce (std::string (type.category)), toJuce (std::string (type.searchWords)) };
            (isInstrument ? instruments : effects).push_back (std::move (entry));
        }

        for (auto& kind : library.byKind())
            for (auto& d : kind.plugins)
                if (takesInstruments || ! d.isInstrument)
                    plugins.push_back ({ d.name, d.manufacturerName, { {}, d }, "Plugins: " + kind.name.toLowerCase(), kind.name });

        // Effects are many, so they have a heading for each category.
        const auto add = [&] (std::vector<Entry>& entries)
        {
            juce::String heading;
            for (auto& e : entries)
            {
                if (std::exchange (heading, e.category) != e.category) all.push_back ({ .name = e.category, .isHeading = true });
                all.push_back (std::move (e));
            }
        };

        for (auto& e : instruments) e.category = "Instruments";

        // What the user marked stands first, and in its place as well.
        std::vector<Entry> favorites;
        for (auto* entries : { &instruments, &effects, &plugins })
            for (auto& e : *entries)
                if (library.isFavorite (favoriteIdOf (e)) && (takesInstruments || entries != &instruments)) { favorites.push_back (e); favorites.back().category = "Favorites"; }
        add (favorites);
        if (takesInstruments) add (instruments);
        add (effects);
        add (plugins);
        filter();
    }

    void filter()
    {
        const auto words = juce::StringArray::fromTokens (search.getText(), " ", {});
        shown.clear();

        for (auto& e : all)
        {
            const auto text = e.name + " " + e.detail + " " + e.searchWords;
            if (e.isHeading)
            {
                if (! shown.empty() && shown.back().isHeading) shown.pop_back();
                shown.push_back (e);
            }
            else if (std::all_of (words.begin(), words.end(), [&] (auto& w) { return text.containsIgnoreCase (w); }))
            {
                shown.push_back (e);
            }
        }

        if (! shown.empty() && shown.back().isHeading) shown.pop_back();
        list.updateContent();
        list.selectRow (shown.empty() ? -1 : 1);
        list.repaint();
    }

    void step (int by)
    {
        int row = list.getSelectedRow() + by;
        while (row > 0 && row < (int) shown.size() && shown[(std::size_t) row].isHeading) row += by;
        if (row > 0 && row < (int) shown.size()) list.selectRow (row);
    }

    int getNumRows() override       { return (int) shown.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool isSelected) override
    {
        if (row >= (int) shown.size()) return;
        const auto& e = shown[(std::size_t) row];
        auto area = juce::Rectangle<int> (width, height).reduced (8, 0);

        if (e.isHeading)
        {
            g.setColour (color::text3);
            return drawText (g, e.name, TextStyle::small, area.withTrimmedTop (4));
        }

        if (isSelected) drawRaised (g, juce::Rectangle<int> (width, height).toFloat(), shade::onFace, size::radiusItem);

        const int detailWidth = juce::jmin (width / 2 - 8, juce::roundToInt (textWidth (e.detail, TextStyle::small)) + 2);
        g.setColour (isSelected ? color::ink : color::text3);
        drawText (g, e.detail, TextStyle::small, area.removeFromRight (detailWidth), juce::Justification::centredRight);
        g.setColour (isSelected ? color::ink : color::text);
        drawText (g, e.name, TextStyle::body, area.withTrimmedRight (6));
    }

    juce::String getNameForRow (int row) override       { return row < (int) shown.size() ? shown[(std::size_t) row].name : juce::String(); }

    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu()) return choose (row);
        if (row < 0 || row >= (int) shown.size() || shown[(std::size_t) row].isHeading) return;
        const auto entry = shown[(std::size_t) row];
        const bool isMarked = library.isFavorite (favoriteIdOf (entry));
        juce::PopupMenu menu;
        menu.addItem (isMarked ? "Remove from favorites" : "Add to favorites", [&w = workspace, type = entry.type, isMarked] { w.perform<commands::DeviceFavorite> ({ type, ! isMarked }); });
        menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withStandardItemHeight (24));
    }

    static juce::String favoriteIdOf (const Entry& e)
    {
        return e.type.plugin ? plugins::PluginLibrary::favoriteId (*e.type.plugin) : plugins::PluginLibrary::favoriteId (e.type.id);
    }

    void choose (int row)
    {
        if (row < 0 || row >= (int) shown.size() || shown[(std::size_t) row].isHeading) return;
        const auto type = shown[(std::size_t) row].type;
        auto& w = workspace;
        const int on = channel, behind = after;
        close();

        // Later, because a plugin takes a moment to load and the list should be gone by then.
        juce::MessageManager::callAsync ([safe = juce::WeakReference (&w), on, behind, type] { if (safe != nullptr) addDevice (*safe, on, type, behind); });
    }

    void close()    { if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss(); }
};
}

void showDevicePicker (Workspace& w, juce::Component& owner, juce::Rectangle<int> beside, int channel, int after)
{
    if (channel == 0) return;
    auto* window = owner.getTopLevelComponent();
    juce::CallOutBox::launchAsynchronously (std::make_unique<Picker> (w, channel, after, owner.findParentComponentOfClass<Pane>()), window->getLocalArea (&owner, beside), window);
}
}
