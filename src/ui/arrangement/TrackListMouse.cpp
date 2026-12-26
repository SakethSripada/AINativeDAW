#include "TrackList.h"
#include "ui/support/Actions.h"
#include "ui/support/TrackActions.h"
#include "ui/support/TrackMenu.h"
#include "ui/support/WindowServices.h"
#include "ui/support/timeline/OwnDrag.h"
#include "ui/theme/Text.h"

/** Pointer handling and editing of the track headers. TrackList.cpp draws them. */
namespace daw::ui
{
namespace
{
const juce::NormalisableRange<double>& levelRange()
{
    static const auto spec = ValueSpec::level ("Level");
    return spec.range;
}
}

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
    if (timeline.current() != nullptr) return;          // another button during a drag

    if (const auto* lane = layout.laneAt (e.y + state.top()))
    {
        workspace.selectTrack (lane->channel);
        if (e.mods.isPopupMenu() || e.x >= getWidth() - 24) showLaneMenu (*lane); else showLaneValues (*lane);
        return;
    }

    if (const auto* row = layout.rowAt (e.y + state.top()); row != nullptr && row->track == masterChannel) return workspace.selectTrack (masterChannel);
    const auto over = find (e.getPosition());
    const auto* t = workspace.scene.track (over.track);
    if (t == nullptr) return;

    if (e.mods.isPopupMenu())
    {
        if (! workspace.selection.hasTrack (over.track)) workspace.selectTrack (over.track);
        if (over.part == Part::arm) return showSourceMenu (workspace, over.track);
        if (over.part == Part::mute || over.part == Part::solo) return trackactions::isolate (workspace, trackactions::chosen (workspace, over.track));
        return showTrackMenu (workspace, *this, over.track, [this, track = over.track] { rename (track); });
    }

    const auto chosen = trackactions::chosen (workspace, over.track);

    switch (over.part)
    {
        case Part::arm:
            workspace.selectTrack (over.track);
            workspace.recording.setArmed (over.track, ! workspace.recording.isArmed (over.track));
            return;

        case Part::solo:
            if (e.mods.isAltDown()) return trackactions::isolate (workspace, chosen);
            [[fallthrough]];

        case Part::mute:
            toggleTo.clear();
            toggled.clear();
            toggles.clear();
            pressed = over;
            for (int number : chosen) toggle (number, over.part);
            break;

        case Part::level:
        case Part::pan:
        {
            const bool isLevel = over.part == Part::level;
            workspace.selection.setTrack (over.track);
            if (e.mods.isAltDown()) return workspace.setProperty (trackRef (over.track), isLevel ? "vol" : "pan", "0");
            held = valuesOf (*t);
            valueDrag.begin (isLevel ? levelRange().convertTo0to1 (juce::jlimit (-100.0, 6.0, held.volume)) : (held.pan + 100.0) / 200.0);
            break;
        }

        case Part::fold:
            state.folded[over.track] = ! layout.isFolded (over.track);
            if (onLayoutChanged) onLayoutChanged();
            return;

        case Part::automation:
            if (onToggleAutomation) onToggleAutomation (over.track);
            return;

        case Part::silence: return cure (over.track);

        case Part::edge:
            if (const auto* row = layout.rowOf (over.track)) heightBefore = row->height;
            break;

        case Part::name:
        case Part::tile:    click (e); break;
        case Part::none:    return;
    }

    pressed = over;
    timeline.press (dragFor (over.part), e);
    repaint();
}

/** With Cmd or Ctrl a row is added to the selection or taken out, with Shift all up to it are added. */
void TrackList::click (const juce::MouseEvent& e)
{
    const int number = find (e.getPosition()).track;
    isSelectingOnRelease = false;

    if (e.mods.isCommandDown()) return workspace.selection.toggleTrack (number);

    if (const auto* from = layout.rowOf (workspace.selection.track()); e.mods.isShiftDown() && from != nullptr)
    {
        const auto first = layout.indexOf (*from), last = layout.indexOf (*layout.rowOf (number));
        std::vector<int> tracks;
        for (auto i = std::min (first, last); i <= std::max (first, last); ++i)
            if (layout.rows()[i].track != masterChannel) tracks.push_back (layout.rows()[i].track);
        return workspace.selection.setTracks (std::move (tracks), from->track);
    }

    isSelectingOnRelease = workspace.selection.tracks().size() > 1 && workspace.selection.hasTrack (number);
    if (! isSelectingOnRelease) workspace.selectTrack (number);
}

std::unique_ptr<CanvasDrag> TrackList::dragFor (Part part)
{
    using Edges = CanvasDrag::Edges;

    OwnDrag::Parts parts;
    parts.finish = [this] { finishDrag (true); };
    parts.abandon = [this] { finishDrag (false); };
    parts.edges = [this] { return moving ? Edges::upright : Edges::none; };
    parts.move = [this, part] (const juce::MouseEvent& e)
    {
        if (part == Part::level || part == Part::pan) dragValue (e);
        else if (part == Part::edge)                  dragEdge (e);
        else if (part == Part::name || part == Part::tile) dragRows (e);
    };

    // One swipe sets a whole column of buttons to the same state.
    if (part == Part::mute || part == Part::solo)
        parts.pass = [this, part] (const juce::MouseEvent& e) { if (const auto over = find (e.getPosition()); over.part == part) toggle (over.track, part); };

    return std::make_unique<OwnDrag> (std::move (parts));
}

void TrackList::dragValue (const juce::MouseEvent& e)
{
    const auto* t = workspace.scene.track (pressed.track);
    if (t == nullptr || ! isRealDrag (e)) return;
    const bool isLevel = pressed.part == Part::level;
    if (! change) change.emplace (workspace, (isLevel ? "Level of " : "Pan of ") + t->name);

    // A knob goes up and to the right.
    e.source.enableUnboundedMouseMovement (true);
    const auto by = e.position - e.mouseDownPosition;
    const auto fraction = valueDrag.move ((by.x - by.y) / 150.0f, e.mods.isShiftDown());
    if (isLevel) held.volume = levelRange().convertFrom0to1 (fraction);
    else         held.pan = std::abs (fraction - 0.5) < 0.02 ? 0.0 : std::round (fraction * 200.0 - 100.0);
    (void) change->update ({ { trackRef (pressed.track), isLevel ? "vol" : "pan", juce::String (isLevel ? held.volume : held.pan, isLevel ? 2 : 0).toStdString() } });
    if (const auto* row = layout.rowOf (pressed.track)) repaint (0, row->y - state.top(), getWidth(), row->height);
}

/** All selected rows get the same height. */
void TrackList::dragEdge (const juce::MouseEvent& e)
{
    if (! isRealDrag (e)) return;
    const int height = juce::jlimit (ArrangementState::smallest, ArrangementState::largest, heightBefore + e.getDistanceFromDragStartY());
    for (int track : trackactions::chosen (workspace, pressed.track)) state.heights[track] = height;
    if (onLayoutChanged) onLayoutChanged();
}

void TrackList::mouseDrag (const juce::MouseEvent& e)       { timeline.drag (e); }

void TrackList::mouseUp (const juce::MouseEvent& e)
{
    timeline.release (e);
    hovered = find (e.getPosition());
    repaint();
}

void TrackList::finishDrag (bool shouldKeep)
{
    if (change && shouldKeep) change->commit();
    change.reset();

    const bool isTileClicked = shouldKeep && pressed.part == Part::tile && ! moving && ! juce::ModifierKeys::currentModifiers.isAnyModifierKeyDown();
    if (std::exchange (moving, {}))
    {
        layout.lift ({}, 0);
        if (onLayoutChanged) onLayoutChanged();     // which groups are folded was settled when it began
    }
    else if (shouldKeep && isSelectingOnRelease && (pressed.part == Part::name || pressed.part == Part::tile)) workspace.selectTrack (pressed.track);
    if (isTileClicked) workspace.open ({ .view = View::sound });

    isSelectingOnRelease = false;
    pressed = {};
    repaint();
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
        for (int track : trackactions::chosen (workspace, over.track)) state.heights.erase (track);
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
        case Cause::pluginMissing:  workspace.open ({ .view = View::sound }); break;
        case Cause::muted:          workspace.setProperty (trackRef (why.by != 0 ? why.by : number), "mute", "off"); break;
        case Cause::otherSoloed:    trackactions::unsoloAll (workspace); break;
        case Cause::levelDown:      workspace.setProperty (trackRef (number), "vol", "0"); break;
        case Cause::none:           break;
    }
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
    if (const auto* lane = pressed.track == 0 ? layout.laneAt (p.y + state.top()) : nullptr) return { values.nameOf (lane->key) + ", automation", { { "Click", "Choose what to draw" }, { "Right click", "Menu" } } };
    const auto over = pressed.track != 0 ? pressed : find (p);
    const auto* t = workspace.scene.track (over.track);
    if (t == nullptr) return { "Tracks", { { shortcutText (Action::addTrack), "New track" } } };

    switch (over.part)
    {
        case Part::arm:     return { t->name + (workspace.recording.isArmed (t->number) ? ", ready to record" : ", record"),
                                     { { "Click", workspace.recording.isArmed (t->number) ? "Don't record" : "Get ready to record" }, { "Right click", "Choose the input" } } };
        case Part::automation: return { t->name + ", automation", { { "Click", state.openLanes.count (t->number) > 0 ? "Hide" : "Show" }, { shortcutText (Action::showAutomation), "Shortcut" } } };
        case Part::mute:    return { t->name + ", mute", { { "Click", t->mute ? "Turn on" : "Mute" }, { "Right click", "Hear only this one, and back" }, { "Drag", "Several tracks" }, { "M", "Shortcut" } } };
        case Part::solo:    return { t->name + ", solo", { { "Click", t->solo ? "Unsolo" : "Solo" }, { "Alt click", "Hear only this one, and back" }, { "Drag", "Several tracks" }, { "S", "Shortcut" } } };
        case Part::tile:    return { t->name, { { "Click", t->isGroup ? "Open its effects" : "Open its sound and effects" }, { "Drag", "Move" }, { "Right click", "Menu" } } };
        case Part::level:   return { t->name + ", volume " + decibelText (valuesOf (*t).volume) + " dB", { { "Drag", "Volume" }, { "Shift drag", "Fine" }, { "Alt click", "0 dB" } } };
        case Part::pan:
        {
            const int pan = juce::roundToInt (valuesOf (*t).pan);
            return { t->name + ", pan " + (pan == 0 ? juce::String ("in the middle") : juce::String (std::abs (pan)) + (pan < 0 ? " left" : " right")),
                     { { "Drag", "Pan" }, { "Shift drag", "Fine" }, { "Alt click", "Middle" } } };
        }
        case Part::fold:    return { t->name, { { "Click", layout.isFolded (t->number) ? "Show its tracks" : "Hide its tracks" } } };
        case Part::silence: return { t->name + ": " + workspace.scene.silenceText (t->number), { { "Click", cureOf (t->number) } } };
        case Part::edge:    return { t->name, { { "Drag", "Height" }, { "Double click", "Usual height" } } };
        case Part::name:
        case Part::none:    break;
    }

    const auto why = workspace.scene.silenceText (t->number);
    return { why.isEmpty() ? t->name : t->name + ": " + why, { { "Click", "Select" }, { "Ctrl or Shift click", "Several" }, { "Double click", "Rename" }, { "Drag", "Move" }, { "Right click", "Menu" } } };
}
}
