#include "ArrangementView.h"
#include "Blade.h"
#include "model/Clips.h"
#include "ui/support/BusyCursor.h"
#include "ui/support/PointerMenu.h"
#include "ui/support/Prompt.h"

/** The menus of clips, their takes, the ruler and the grid. */
namespace daw::ui
{
void ArrangementView::addClipChoices (juce::PopupMenu& menu)
{
    menu.addSectionHeader ("When clips overlap");
    menu.addItem ("Cut the one below", true, state.cutsBelow, [this] { state.cutsBelow = true; rememberView(); });
    menu.addItem ("Keep both, and crossfade audio", true, ! state.cutsBelow, [this] { state.cutsBelow = false; rememberView(); });
    menu.addSectionHeader ("When clips are moved or copied");
    menu.addItem ("Automation goes along", true, state.movesAutomation, [this] { state.movesAutomation = true; rememberView(); });
    menu.addItem ("Automation stays", true, ! state.movesAutomation, [this] { state.movesAutomation = false; rememberView(); });
}

void ArrangementView::askForPatternName (int number)
{
    if (const auto* p = workspace.scene.pattern (number))
        askForText (*this, "Rename pattern", p->name, [this, number] (juce::String name) { workspace.setProperty ({ Kind::pattern, number }, "name", name); });
}

void ArrangementView::showRulerMenu (Ticks at)
{
    juce::PopupMenu menu;
    menu.addItem ("New section here", [this, at] { sections.add (at); });
    menu.addSubMenu ("Ready pattern here", patternActions.readyMenu (at));
    menu.addItem ("Change tempo here", [this, at] { songTime.addTempo (at); });
    menu.addItem ("Change time signature here", [this, at] { songTime.addMeter (at); });
    menu.showMenuAsync (menuAtPointer().withMinimumWidth (180).withStandardItemHeight (24));
}

juce::PopupMenu ArrangementView::takesMenu (int clip)
{
    juce::PopupMenu menu;
    const auto* item = workspace.scene.clip (clip);

    for (int take = 1; item != nullptr && take <= item->take.count; ++take)
        menu.addItem ("Take " + juce::String (take), true, take == item->take.chosen,
                      [this, clip, take] { workspace.setProperty ({ Kind::clip, clip }, "take", juce::String (take)); });

    return menu;
}

void ArrangementView::showClipMenu (int clip, Ticks at)
{
    if (workspace.scene.clip (clip) != nullptr)
        clipMenu (clip, at).showMenuAsync (menuAtPointer().withMinimumWidth (220).withStandardItemHeight (24));
}

juce::PopupMenu ArrangementView::clipMenu (int clip, Ticks at)
{
    juce::PopupMenu menu;
    const auto* item = workspace.scene.clip (clip);
    if (item == nullptr) return menu;
    const auto* pattern = workspace.scene.pattern (item->pattern);
    const int number = item->pattern;

    const auto add = [&] (juce::String text, juce::String shortcut, Icon icon, std::function<void()> run, bool isEnabled = true)
    {
        juce::PopupMenu::Item row (text);
        row.shortcutKeyDescription = shortcut;
        row.isEnabled = isEnabled;
        if (icon != Icon::none) row.image = iconDrawable (icon, color::text2);
        row.action = std::move (run);
        menu.addItem (std::move (row));
    };

    const auto run = [this] (Action a) { return [this, a] { actions.perform (a); }; };
    const auto cut = blade::placeIn (item->start, item->end(), at, state.step (workspace.scene.bar()), workspace.scene.bars());
    add ("Slice here", {}, Icon::scissors, [this, clip, cut] { actions.split (clip, *cut); }, cut.has_value());
    if (const auto bar = actions.barIn (clip, at)) add ("Make bar " + juce::String (workspace.scene.bars().barAt (bar->start)) + " different", {}, Icon::pencil, [this, clip, at] { actions.makeBarDifferent (clip, at); });
    add ("Duplicate", shortcutText (Action::duplicate), Icon::copy, run (Action::duplicate));
    const bool isShared = pattern != nullptr && pattern->uses > 1;
    add ("Loop this clip", shortcutText (Action::loopClip), Icon::loop, [this, clip] { workspace.transport.setLoopedClip (clip); });
    if (item->take.count > 1) menu.addSubMenu ("Takes", takesMenu (clip));
    if (! item->audio) add ("Make unique", isShared ? shortcutText (Action::makeUnique) : juce::String ("Used once"), Icon::link, run (Action::makeUnique), isShared);
    menu.addSeparator();
    add (item->mute ? "Unmute" : "Mute", shortcutText (Action::muteSelection), Icon::mute, run (Action::muteSelection));

    if (item->audio)
    {
        const auto toggle = [this, clip] (const char* property, bool isOn) { return [=, this] { workspace.setProperty ({ Kind::clip, clip }, property, isOn ? "off" : "on"); }; };
        add (item->audio->reversed ? "Play forward" : "Play backward", {}, Icon::none, toggle ("reverse", item->audio->reversed));
        add (item->audio->loops ? "Play the sound once" : "Repeat the sound to fill the clip", {}, Icon::waveform, toggle ("loop", item->audio->loops));
        const auto touches = [&] (const ClipItem& c) { return c.audio && c.number != clip && c.owner == item->owner && c.start <= item->end() + clips::touching && c.end() >= item->start - clips::touching; };
        const auto& all = workspace.scene.clipList();
        if (std::any_of (all.begin(), all.end(), touches))
            add ("Crossfade with its neighbors", {}, Icon::none, [this, clip] { workspace.run ("Crossfade", "clip.crossfade([" + toJuce (Ref { Kind::clip, clip }.toString()) + "], len=1/2)"); });
        add ("Rename clip", {}, Icon::pencil, [this, clip, name = item->audio->name]
        {
            askForText (*this, "Rename clip", name, [this, clip] (juce::String text) { workspace.setProperty ({ Kind::clip, clip }, "name", text); });
        });
    }
    else add ("Rename pattern", {}, Icon::pencil, [this, number] { askForPatternName (number); });
    menu.addSeparator();
    add ("Bounce to a new track", {}, Icon::waveform, [this] { actions.bounce (true); });
    if (actions.canHandOver()) add ("Hand over from the first to the second", {}, Icon::none, [this] { actions.handOver(); });
    if (item->audio) add ("Make a new file", {}, Icon::none, [this] { actions.bounce (false); });

    if (item->audio)
    {
        const auto runOn = [this, clip] (const char* label, const juce::String& command, const char* arguments = "")
        {
            const BusyCursor busy;
            if (const auto done = workspace.run (label, command + "(" + toJuce (Ref { Kind::clip, clip }.toString()) + arguments + ")")) workspace.openAdded (done->changes);
        };
        add ("Split into tones and hits", {}, Icon::none, [runOn] { runOn ("Split clip", "audio.split", ", into=hits"); });
        add ("Cut into pads", {}, Icon::none, [runOn] { runOn ("Cut into pads", "audio.chop"); });
    }

    menu.addSeparator();
    add ("Delete", shortcutText (Action::remove), Icon::bin, run (Action::remove));
    return menu;
}
}
