#include "TrackList.h"
#include "commands/TrackCommands.h"
#include "ui/support/WindowServices.h"
#include "ui/support/CanvasDrag.h"
#include "ui/support/Actions.h"
#include "ui/support/TrackMenu.h"
#include "ui/theme/Text.h"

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
    if (const auto* lane = layout.laneAt (e.y + state.top()))
    {
        workspace.selectTrack (lane->channel);
        if (e.mods.isPopupMenu() || e.x >= getWidth() - 24) showLaneMenu (*lane);
        return;
    }

    if (const auto* row = layout.rowAt (e.y + state.top()); row != nullptr && row->track == masterChannel) return workspace.selectTrack (masterChannel);
    pressed = find (e.getPosition());
    const auto* t = workspace.scene.track (pressed.track);
    if (t == nullptr) return;

    if (e.mods.isPopupMenu())
    {
        workspace.selectTrack (pressed.track);
        const auto [number, part] = std::exchange (pressed, {});
        if (part == Part::arm) return showSourceMenu (workspace, number);
        return showTrackMenu (workspace, number, [this, track = number] { rename (track); });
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

        case Part::automation:
            if (onToggleAutomation) onToggleAutomation (std::exchange (pressed, {}).track);
            break;

        case Part::silence: cure (std::exchange (pressed, {}).track); break;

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
            const auto width = placesOf (*row, *workspace.scene.track (pressed.track)).fader.getWidth();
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
            const int y = e.y + state.top();
            const auto* over = layout.rowOrLanesAt (juce::jlimit (0, juce::jmax (0, layout.totalHeight() - 1), y));
            const int place = over == nullptr ? 0 : y < over->y + over->height / 2 ? over->y : over->end();
            if (std::exchange (insertionY, place) != place) repaint();
            break;
        }

        case Part::arm:
        case Part::fold:
        case Part::automation:
        case Part::silence:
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
    const auto* above = insertionY > 0 ? layout.rowOrLanesAt (insertionY - 1) : nullptr;
    if (above != nullptr && above->track == masterChannel) above = layout.rows().size() > 1 ? above - 1 : nullptr;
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
    setHoveredLane (layout.laneAt (e.y + state.top()));
    const auto now = find (e.getPosition());
    setMouseCursor (now.part == Part::edge ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
    if (now == hovered) return;

    for (int track : { hovered.track, now.track })
        if (const auto* row = layout.rowOf (track)) repaint (0, row->y - state.top(), getWidth(), row->height);
    hovered = now;
}

void TrackList::mouseExit (const juce::MouseEvent&)
{
    setHoveredLane (nullptr);
    if (const auto* row = layout.rowOf (std::exchange (hovered, {}).track)) repaint (0, row->y - state.top(), getWidth(), row->height);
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

void TrackList::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)     { if (! timeline.wheel (e, wheel)) juce::Component::mouseWheelMove (e, wheel); }

//==============================================================================
/** Does away with what keeps a track silent. */
void TrackList::cure (int number)
{
    using Cause = commands::Silence::Cause;
    const auto why = workspace.scene.silenceOf (number);
    const auto* row = layout.rowOf (number);
    const auto* t = workspace.scene.track (number);
    if (row == nullptr || t == nullptr) return;
    workspace.selectTrack (number);

    switch (why.cause)
    {
        case Cause::noInstrument:   servicesOf (*this).pick ({ .what = PickerRequest::What::changeSound, .track = number, .from = localAreaToGlobal (placesOf (*row, *t).silence) }); break;
        case Cause::pluginMissing:  if (workspace.onOpenEditor) workspace.onOpenEditor (Editor::devices); break;
        case Cause::muted:          workspace.setProperty (trackRef (why.by != 0 ? why.by : number), "mute", "off"); break;
        case Cause::otherSoloed:    unsoloAll(); break;
        case Cause::levelDown:      workspace.setProperty (trackRef (number), "vol", "0"); break;
        case Cause::none:           break;
    }
}

/** One click has to be enough, also when several are soloed. */
void TrackList::unsoloAll()
{
    ProjectDrag off (workspace, "Unsolo");
    std::vector<commands::Session::PropertyValue> values;
    for (auto& t : workspace.scene.trackList()) if (t.solo) values.push_back ({ trackRef (t.number), "solo", "off" });
    if (const auto status = off.update (values); ! status) return workspace.report (status.error());
    off.commit();
}

/** What a click on the reason does. */
juce::String TrackList::cureOf (int number) const
{
    using Cause = commands::Silence::Cause;

    switch (workspace.scene.silenceOf (number).cause)
    {
        case Cause::noInstrument:   return "Choose a sound";
        case Cause::pluginMissing:  return "Show its devices";
        case Cause::muted:          return "Unmute";
        case Cause::otherSoloed:    return "Hear all tracks";
        case Cause::levelDown:      return "0 dB";
        case Cause::none:           break;
    }

    return {};
}

void TrackList::rename (int number)
{
    const auto* row = layout.rowOf (number);
    const auto* t = workspace.scene.track (number);
    if (row == nullptr || t == nullptr) return;

    editor = std::make_unique<juce::TextEditor>();
    editor->setFont (fontFor (TextStyle::body));
    editor->setJustification (juce::Justification::centredLeft);
    editor->setText (t->name, false);
    addAndMakeVisible (*editor);
    editor->setBounds (placesOf (*row, *t).name.expanded (4, 0));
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

Hint TrackList::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (const auto* lane = pressed.track == 0 ? layout.laneAt (p.y + state.top()) : nullptr) return { values.nameOf (lane->key) + ", automation", { { "Right click", "Menu" } } };
    const auto over = pressed.track != 0 ? pressed : find (p);
    const auto* t = workspace.scene.track (over.track);
    if (t == nullptr) return { "Tracks", { { shortcutText (Action::addTrack), "Add a sound" } } };

    switch (over.part)
    {
        case Part::arm:     return { t->name + (workspace.recording.isArmed (t->number) ? ", ready to record" : ", record"),
                                     { { "Click", workspace.recording.isArmed (t->number) ? "Don't record" : "Get ready to record" }, { "Right click", "Choose the input" } } };
        case Part::automation: return { t->name + ", automation", { { "Click", state.openLanes.count (t->number) > 0 ? "Hide" : "Show" }, { shortcutText (Action::showAutomation), "Shortcut" } } };
        case Part::mute:    return { t->name + ", mute", { { "Click", t->mute ? "Unmute" : "Mute" }, { "Drag", "Several tracks" }, { "M", "Shortcut" } } };
        case Part::solo:    return { t->name + ", solo", { { "Click", t->solo ? "Unsolo" : "Solo" }, { "Drag", "Several tracks" }, { "S", "Shortcut" } } };
        case Part::fader:   return { t->name + ", " + decibelText (t->volume) + " dB", { { "Drag", "Level" }, { "Shift drag", "Fine" }, { "Alt click", "0 dB" } } };
        case Part::fold:    return { t->name, { { "Click", state.folded.count (t->number) > 0 ? "Show its tracks" : "Hide its tracks" } } };
        case Part::silence: return { t->name + ": " + workspace.scene.silenceText (t->number), { { "Click", cureOf (t->number) } } };
        case Part::edge:    return { t->name, { { "Drag", "Height" }, { "Double click", "Usual height" } } };
        case Part::name:
        case Part::none:    break;
    }

    const auto why = workspace.scene.silenceText (t->number);
    return { why.isEmpty() ? t->name : t->name + ": " + why, { { "Click", "Select" }, { "Double click", "Rename" }, { "Drag", "Reorder" }, { "Right click", "Menu" } } };
}
}
