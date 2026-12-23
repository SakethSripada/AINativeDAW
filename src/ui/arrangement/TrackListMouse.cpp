#include "TrackList.h"
#include "commands/TrackCommands.h"
#include "ui/support/CanvasDrag.h"
#include "ui/support/Actions.h"
#include "ui/theme/Text.h"
#include "ui/theme/TrackColours.h"

/** Pointer handling and editing of the track headers. TrackList.cpp draws them. */
namespace daw::ui
{
void TrackList::toggle (int number, Part part)
{
    const auto* t = workspace.scene.track (number);
    if (t == nullptr || ! toggled.insert (number).second) return;
    const bool isOn = part == Part::mute ? t->mute : t->solo;
    if (toggleTo.isEmpty()) toggleTo = isOn ? "off" : "on";
    if (! change) change.emplace (workspace, part == Part::mute ? "Mute" : "Solo");
    toggles.push_back ({ trackRef (number), part == Part::mute ? "mute" : "solo", toggleTo.toStdString() });
    if (const auto status = change->update (toggles); ! status) workspace.report (status.error());
}

void TrackList::mouseDown (const juce::MouseEvent& e)
{
    pressed = find (e.getPosition());
    const auto* t = workspace.scene.track (pressed.track);
    if (t == nullptr) return;

    if (e.mods.isPopupMenu())
    {
        workspace.selectTrack (pressed.track);
        const auto [number, part] = std::exchange (pressed, {});
        if (part == Part::arm) return sourceMenu (number).showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (220).withStandardItemHeight (24));
        return showMenu (number);
    }

    switch (pressed.part)
    {
        case Part::arm:
            workspace.selectTrack (pressed.track);
            workspace.recording.setArmed (pressed.track, ! workspace.recording.isArmed (pressed.track));
            break;

        case Part::mute:
        case Part::solo:
            toggleTo.clear();
            toggled.clear();
            toggles.clear();
            toggle (pressed.track, pressed.part);
            break;

        case Part::fader:
            if (e.mods.isAltDown())
            {
                workspace.setProperty (trackRef (pressed.track), "vol", "0");
                pressed = {};
                break;
            }

            faderDrag.begin (levelSpec.range.convertTo0to1 (juce::jlimit (-100.0, 6.0, t->volume)));
            change.emplace (workspace, "Level of " + t->name);
            break;

        case Part::fold:
            if (state.folded.erase (pressed.track) == 0) state.folded.insert (pressed.track);
            if (onLayoutChanged) onLayoutChanged();
            break;

        case Part::edge:
            if (const auto* row = layout.rowOf (pressed.track)) heightBefore = row->height;
            break;

        case Part::name:    workspace.selectTrack (pressed.track); break;
        case Part::none:    break;
    }

    repaint();
}

void TrackList::mouseDrag (const juce::MouseEvent& e)
{
    const auto* row = layout.rowOf (pressed.track);
    if (row == nullptr) return;

    switch (pressed.part)
    {
        // One swipe sets a whole column of buttons to the same state.
        case Part::mute:
        case Part::solo:
            if (const auto over = find (e.getPosition()); over.part == pressed.part) toggle (over.track, over.part);
            break;

        case Part::fader:
        {
            if (! change) break;
            e.source.enableUnboundedMouseMovement (true);
            const auto width = Places (*row, *workspace.scene.track (pressed.track), state.scrollY, getWidth()).fader.getWidth();
            const auto level = levelSpec.range.convertFrom0to1 (faderDrag.move ((e.position.x - e.mouseDownPosition.x) / width, e.mods.isShiftDown()));
            (void) change->update ({ { trackRef (pressed.track), "vol", juce::String (level, 2).toStdString() } });
            break;
        }

        case Part::edge:
        {
            const int height = juce::jlimit (ArrangementState::smallest, ArrangementState::largest, heightBefore + e.getDistanceFromDragStartY());
            state.heights[pressed.track] = height;
            if (onLayoutChanged) onLayoutChanged();
            break;
        }

        case Part::name:
        {
            if (! isRealDrag (e)) break;
            const int y = e.y + state.scrollY;
            const auto* over = layout.rowAt (juce::jlimit (0, juce::jmax (0, layout.totalHeight() - 1), y));
            const int place = over == nullptr ? 0 : y < over->y + over->height / 2 ? over->y : over->bottom();
            if (std::exchange (insertionY, place) != place) repaint();
            break;
        }

        case Part::arm:
        case Part::fold:
        case Part::none:    break;
    }
}

void TrackList::mouseUp (const juce::MouseEvent& e)
{
    if (change) change->commit();
    change.reset();
    if (insertionY >= 0) dropTrack();
    insertionY = -1;
    pressed = {};
    hovered = find (e.getPosition());
    repaint();
}

void TrackList::dropTrack()
{
    const auto* above = insertionY > 0 ? layout.rowAt (insertionY - 1) : nullptr;
    if (above != nullptr && above->track == pressed.track) return;

    commands::TrackMove::Args args { { TrackRef { pressed.track } }, {}, {} };

    // Below the header of an open group means inside it.
    if (above != nullptr && above->isGroup && state.folded.count (above->track) == 0) args.in = TrackRef { above->track };
    else if (above != nullptr)                                                        args.after = TrackRef { above->track };
    workspace.perform<commands::TrackMove> (args);
}

bool TrackList::cancelDrag()
{
    const bool wasDragging = change.has_value() || insertionY >= 0;
    change.reset();
    insertionY = -1;
    pressed = {};
    repaint();
    return wasDragging;
}

void TrackList::mouseMove (const juce::MouseEvent& e)
{
    const auto now = find (e.getPosition());
    setMouseCursor (now.part == Part::edge ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
    if (now == hovered) return;

    for (int track : { hovered.track, now.track })
        if (const auto* row = layout.rowOf (track)) repaint (0, row->y - state.scrollY, getWidth(), row->height);
    hovered = now;
}

void TrackList::mouseExit (const juce::MouseEvent&)
{
    if (const auto* row = layout.rowOf (std::exchange (hovered, {}).track)) repaint (0, row->y - state.scrollY, getWidth(), row->height);
}

void TrackList::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto over = find (e.getPosition());
    if (over.part == Part::name) rename (over.track);

    if (over.part == Part::edge)
    {
        state.heights.erase (over.track);
        if (onLayoutChanged) onLayoutChanged();
    }
}

void TrackList::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)     { if (onWheel) onWheel (e, wheel); }

//==============================================================================
void TrackList::rename (int number)
{
    const auto* row = layout.rowOf (number);
    const auto* t = workspace.scene.track (number);
    if (row == nullptr || t == nullptr) return;

    editor = std::make_unique<juce::TextEditor>();
    editor->setFont (fontFor (TextStyle::body));
    editor->setText (t->name, false);
    addAndMakeVisible (*editor);
    editor->setBounds (Places (*row, *t, state.scrollY, getWidth()).name.expanded (4, 0));
    editor->selectAll();
    editor->grabKeyboardFocus();
    editor->onReturnKey = editor->onFocusLost = [this, number] { finishRename (number, true); };
    editor->onEscapeKey = [this, number] { finishRename (number, false); };
}

void TrackList::finishRename (int number, bool shouldKeep)
{
    if (editor == nullptr) return;
    const auto name = editor->getText().trim();

    // The editor is still on the stack when it reports a key.
    juce::MessageManager::callAsync ([old = std::shared_ptr<juce::TextEditor> (std::move (editor))] {});
    if (const auto* t = workspace.scene.track (number); t != nullptr && shouldKeep && name.isNotEmpty() && name != t->name)
        workspace.setProperty (trackRef (number), "name", name);
}

/** What the track is recorded from. */
juce::PopupMenu TrackList::sourceMenu (int number)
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

void TrackList::showMenu (int number)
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
        item.action = [this, number, hex = "#" + c.colour.toDisplayString (false)] { workspace.setProperty (trackRef (number), "colour", hex); };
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

    add ("Rename", Action::renameTrack, Icon::pencil, [this, number] { rename (number); });
    menu.addSubMenu ("Colour", colours);
    add ("Duplicate", Action::duplicateTrack, Icon::copy, [this, number] { workspace.perform<commands::TrackCopy> ({ TrackRef { number }, {} }); });
    if (! t->isGroup) add ("Group", Action::groupTracks, Icon::folder, [this, number] { workspace.perform<commands::TrackGroup> ({ "Group", std::vector { TrackRef { number } } }); });
    if (! t->isGroup) menu.addSubMenu ("Record from", sourceMenu (number));
    menu.addSeparator();
    add ("Delete", Action::deleteTrack, Icon::bin, [this, number] { workspace.perform<commands::TrackDelete> ({ { TrackRef { number } } }); });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (200).withStandardItemHeight (24));
}

Hint TrackList::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const auto over = pressed.track != 0 ? pressed : find (p);
    const auto* t = workspace.scene.track (over.track);
    if (t == nullptr) return { "Tracks", { { shortcutText (Action::addTrack), "New track" } } };

    switch (over.part)
    {
        case Part::arm:     return { t->name + (workspace.recording.isArmed (t->number) ? ", ready to record" : ", record"),
                                     { { "Click", workspace.recording.isArmed (t->number) ? "Don't record" : "Get ready to record" }, { "Right click", "Choose the input" } } };
        case Part::mute:    return { t->name + ", mute", { { "Click", t->mute ? "Unmute" : "Mute" }, { "Drag", "Several tracks" }, { "M", "Shortcut" } } };
        case Part::solo:    return { t->name + ", solo", { { "Click", t->solo ? "Unsolo" : "Solo" }, { "Drag", "Several tracks" }, { "S", "Shortcut" } } };
        case Part::fader:   return { t->name + ", " + decibelText (t->volume) + " dB", { { "Drag", "Level" }, { "Shift drag", "Fine" }, { "Alt click", "0 dB" } } };
        case Part::fold:    return { t->name, { { "Click", state.folded.count (t->number) > 0 ? "Show its tracks" : "Hide its tracks" } } };
        case Part::edge:    return { t->name, { { "Drag", "Height" }, { "Double click", "Usual height" } } };
        case Part::name:
        case Part::none:    break;
    }

    return { t->name, { { "Click", "Select" }, { "Double click", "Rename" }, { "Drag", "Reorder" }, { "Right click", "Menu" } } };
}
}
