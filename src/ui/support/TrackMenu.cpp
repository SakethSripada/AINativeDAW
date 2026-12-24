#include "TrackMenu.h"
#include "commands/Properties.h"
#include "commands/TrackSound.h"
#include "ui/support/Actions.h"
#include "ui/support/Prompt.h"
#include "ui/support/TrackActions.h"
#include "ui/support/WindowServices.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Surface.h"
#include "ui/theme/TrackColors.h"

namespace daw::ui
{
#if JUCE_MAC
constexpr const char* isolateKeys = "Option click S";
#else
constexpr const char* isolateKeys = "Alt click S";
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
/** Playing the track from a recording of itself, and turning it into one. */
void addSoundActions (juce::PopupMenu& menu, Workspace& workspace, const TrackItem& t)
{
    const auto& project = workspace.session.project();
    const auto frozen = commands::findProperty (project, trackRef (t.number), "frozen");
    const bool isFrozen = frozen && frozen->get (project, trackRef (t.number)) == "on";
    const auto ref = toJuce (trackRef (t.number).toString());

    if (isFrozen)       menu.addItem ("Unfreeze", [&workspace, ref] { workspace.run ("Unfreeze track", ref + ".frozen = off"); });
    else if (! t.isGroup) menu.addItem ("Freeze", [&workspace, ref] { workspace.render ("Freeze track", ref + ".frozen = on"); });
    menu.addItem ("Render to a new track", [&workspace, ref] { workspace.render ("Render track", "track.render(" + ref + ")"); });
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
    if (isOne) addSoundActions (menu, workspace, *t);
    menu.addSeparator();
    add ("Delete", shortcutText (Action::deleteTrack), Icon::bin, [&workspace, chosen] { actions::remove (workspace, chosen); });
    return menu;
}

void showTrackMenu (Workspace& workspace, juce::Component& view, int number, std::function<void()> rename)
{
    trackMenu (workspace, view, number, std::move (rename)).showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (200).withStandardItemHeight (24));
}
}
