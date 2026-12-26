#include "TrackMenu.h"
#include "commands/TrackSound.h"
#include "ui/support/Actions.h"
#include "ui/support/PointerMenu.h"
#include "ui/support/Prompt.h"
#include "ui/support/TrackActions.h"
#include "ui/support/WindowServices.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Surface.h"
#include "ui/theme/TrackColors.h"

namespace daw::ui
{
#if JUCE_MAC
constexpr const char* isolateKeys = "Option click solo";
#else
constexpr const char* isolateKeys = "Alt click solo";
#endif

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
constexpr int longMenu = 20;            // the most values of a device in one menu before they are divided
constexpr int fewest = 3;               // values that are worth a menu of their own

/** The part of a device that a value belongs to, by its name: "Filter 1" of "Filter 1 cutoff", or "Noise" of "Noise level". */
juce::String partOf (const juce::String& name, bool withNumber)
{
    const auto words = juce::StringArray::fromTokens (name, " ", {});
    const bool isNumbered = words.size() > 1 && words[1].containsOnly ("0123456789");
    return withNumber && isNumbered ? words[0] + " " + words[1] : words[0];
}

/** Those of a small device one after another; those of a large one by its parts. */
template <class Add>
juce::PopupMenu valuesMenu (const std::vector<AutomationChoices::Choice>& values, Add&& add)
{
    juce::PopupMenu menu;
    if ((int) values.size() <= longMenu)
    {
        for (auto& c : values) add (menu, c, c.name);
        return menu;
    }

    std::map<juce::String, int> sizes;
    for (auto& c : values)
        for (auto& part : std::set<juce::String> { partOf (c.name, true), partOf (c.name, false) }) ++sizes[part];

    std::vector<std::pair<juce::String, juce::PopupMenu>> parts;
    for (auto& c : values)
    {
        const auto exact = partOf (c.name, true), wide = partOf (c.name, false);
        const auto part = sizes[exact] >= fewest ? exact : wide;
        if (sizes[part] < fewest) { add (menu, c, c.name); continue; }

        auto found = std::ranges::find (parts, part, [] (auto& p) { return p.first; });
        if (found == parts.end()) found = parts.insert (parts.end(), { part, {} });
        const auto rest = c.name.substring (part.length()).trim();
        add (found->second, c, rest.isEmpty() || rest.containsOnly ("0123456789") ? c.name : rest.substring (0, 1).toUpperCase() + rest.substring (1));
    }

    if (menu.getNumItems() > 0) menu.addSeparator();
    for (auto& [part, own] : parts) menu.addSubMenu (part, own);
    return menu;
}
}

juce::PopupMenu automationMenu (Workspace& workspace, int channel, std::function<void (const AutomationKey&)> choose)
{
    if (choose == nullptr) choose = [&workspace] (const AutomationKey& key) { if (workspace.onShowAutomation) workspace.onShowAutomation (key); };
    const auto choices = automationChoices (workspace.session.project(), channel);
    juce::PopupMenu menu;

    const auto add = [&] (juce::PopupMenu& to, const AutomationChoices::Choice& c, const juce::String& name)
    {
        to.addItem (name, true, workspace.scene.curve (c.key) != nullptr, [choose, key = c.key] { choose (key); });
    };

    for (auto& c : choices.channel) add (menu, c, c.name);
    if (! choices.devices.empty()) menu.addSeparator();

    for (auto& device : choices.devices) menu.addSubMenu (device.name, valuesMenu (device.values, add));

    return menu;
}

void askForTrackName (Workspace& workspace, juce::Component& owner, int number)
{
    if (const auto* t = workspace.scene.track (number))
        askForText (owner, "Rename track", t->name, [&workspace, number] (juce::String name) { workspace.setProperty (trackRef (number), "name", name); });
}

void showSourceMenu (Workspace& workspace, int number)
{
    sourceMenu (workspace, number).showMenuAsync (menuAtPointer().withMinimumWidth (220).withStandardItemHeight (24));
}

namespace
{
/** Every color of the palette to click on, two rows of six. */
class Swatches final : public juce::PopupMenu::CustomComponent
{
public:
    Swatches (std::optional<juce::Colour> c, std::function<void (juce::Colour)> choose) : CustomComponent (false), current (c), onChoose (std::move (choose)) {}

    void getIdealSize (int& width, int& height) override        { width = 6 * cell + 2 * margin; height = 2 * cell + 8; }

    void paint (juce::Graphics& g) override
    {
        for (int i = 0; i < (int) trackPalette().size(); ++i)
        {
            const auto area = areaOf (i).toFloat();
            const auto c = trackPalette()[(std::size_t) i].color;
            fillRounded (g, area, i == hovered ? TrackColors::of (c).hover : c, size::radiusItem);
            if (current == c || i == hovered) drawSolidRing (g, area.expanded (1.0f), size::radiusItem, i == hovered ? color::text : color::select);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override         { if (std::exchange (hovered, at (e.getPosition())) != hovered) repaint(); }
    void mouseDrag (const juce::MouseEvent& e) override         { mouseMove (e); }
    void mouseExit (const juce::MouseEvent&) override           { hovered = -1; repaint(); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = at (e.getPosition());
        if (i < 0) return;
        onChoose (trackPalette()[(std::size_t) i].color);
        triggerMenuItem();
    }

private:
    static constexpr int cell = 26, margin = 12;
    std::optional<juce::Colour> current;
    std::function<void (juce::Colour)> onChoose;
    int hovered = -1;

    static juce::Rectangle<int> areaOf (int i)                  { return juce::Rectangle<int> (margin + i % 6 * cell, 4 + i / 6 * cell, cell, cell).reduced (3); }
    static int at (juce::Point<int> p)
    {
        for (int i = 0; i < (int) trackPalette().size(); ++i) if (areaOf (i).expanded (3).contains (p)) return i;
        return -1;
    }
};
}

void addSwatches (juce::PopupMenu& menu, std::optional<juce::Colour> current, std::function<void (juce::Colour)> choose)
{
    menu.addCustomItem (-1, std::make_unique<Swatches> (current, std::move (choose)), nullptr, "Color");
}

juce::PopupMenu trackMenu (Workspace& workspace, juce::Component& view, int number, std::function<void()> rename)
{
    namespace actions = trackactions;
    juce::PopupMenu menu;
    const auto* t = workspace.scene.track (number);
    if (t == nullptr) return menu;

    const auto chosen = actions::chosen (workspace, number);
    const bool isOne = chosen.size() == 1;
    const auto& scene = workspace.scene;
    const bool isSameColor = std::all_of (chosen.begin(), chosen.end(), [&] (int n) { return scene.track (n)->color == t->color; });
    const bool hasGroup = std::any_of (chosen.begin(), chosen.end(), [&] (int n) { return scene.track (n)->isGroup; });

    const auto add = [&] (juce::String text, juce::String key, Icon icon, std::function<void()> run, bool isEnabled = true)
    {
        juce::PopupMenu::Item item (text);
        item.shortcutKeyDescription = key;
        item.isEnabled = isEnabled;
        if (icon != Icon::none) item.image = iconDrawable (icon, color::text2);
        item.action = std::move (run);
        menu.addItem (std::move (item));
    };

    if (! isOne) menu.addSectionHeader (juce::String (chosen.size()) + " tracks");
    addSwatches (menu, isSameColor ? std::optional (t->color) : std::nullopt, [&workspace, chosen] (juce::Colour c)
    {
        actions::set (workspace, chosen, "color", "'#" + c.toDisplayString (false) + "'", chosen.size() == 1 ? "Color track" : "Color tracks");
    });
    menu.addSeparator();

    add ("Rename", shortcutText (Action::renameTrack), Icon::pencil, std::move (rename), isOne);

    const auto* track = workspace.session.project().track (number);
    const bool hasSound = track != nullptr && ! t->isGroup && commands::kindOf (workspace.session.project(), *track) != commands::TrackKind::audio;
    add ("Change sound...", {}, Icon::none, [from = juce::Component::SafePointer (&view), number]
    {
        if (from != nullptr) servicesOf (*from).pick ({ .what = PickerRequest::What::changeSound, .track = number, .from = juce::Rectangle<int>().withPosition (juce::Desktop::getMousePosition()) });
    }, isOne && hasSound);
    add ("Duplicate", shortcutText (Action::duplicateTrack), Icon::copy, [&workspace, chosen] { actions::duplicate (workspace, chosen); });
    add ("Group", shortcutText (Action::groupTracks), Icon::folder, [&workspace, chosen] { actions::group (workspace, chosen); });
    add ("Ungroup", {}, Icon::none, [&workspace, chosen] { actions::ungroup (workspace, chosen); }, hasGroup);
    menu.addSeparator();

    add (actions::areAll (scene, chosen, &TrackItem::mute) ? "Unmute" : "Mute", shortcutText (Action::muteTrack), Icon::mute, [&workspace, chosen] { actions::toggleMute (workspace, chosen); });
    add (actions::areAll (scene, chosen, &TrackItem::solo) ? "Unsolo" : "Solo", shortcutText (Action::soloTrack), Icon::headphones, [&workspace, chosen] { actions::toggleSolo (workspace, chosen); });
    add (isOne ? "Hear only this track" : "Hear only these tracks", isolateKeys, Icon::none,
         [&workspace, chosen] { actions::isolate (workspace, chosen); });
    menu.addSeparator();

    menu.addSubMenu ("Automate", automationMenu (workspace, number), isOne);
    if (! t->isGroup) menu.addSubMenu ("Record from", sourceMenu (workspace, number), isOne);
    if (actions::canFreeze (scene, chosen)) add (actions::areFrozen (workspace, chosen) ? "Unfreeze" : "Freeze", {}, Icon::none, [&workspace, chosen] { actions::toggleFreeze (workspace, chosen); });
    add (isOne ? "Render to a new track" : "Render together to a new track", {}, Icon::none, [&workspace, chosen] { actions::render (workspace, chosen); });
    menu.addSeparator();
    add ("Delete", shortcutText (Action::deleteTrack), Icon::bin, [&workspace, chosen] { actions::remove (workspace, chosen); });
    return menu;
}

void showTrackMenu (Workspace& workspace, juce::Component& view, int number, std::function<void()> rename)
{
    trackMenu (workspace, view, number, std::move (rename)).showMenuAsync (menuAtPointer().withMinimumWidth (200).withStandardItemHeight (24));
}
}
