#include "MixerStrip.h"
#include "ui/devices/DeviceActions.h"
#include "ui/support/ChannelValues.h"
#include "ui/support/KnobMenu.h"
#include "ui/support/WindowServices.h"
#include "ui/support/Prompt.h"
#include "ui/support/TrackMenu.h"

/** Layout and pointer handling of a strip. MixerStripPaint.cpp draws it. */
namespace daw::ui
{
namespace
{
ValueSpec faderSpec()
{
    auto s = ValueSpec::level ("Level");
    s.detent = 0.0;
    return s;
}
}

MixerStrip::MixerStrip (Workspace& w, StripGroup& g, int number) : channel (number), workspace (w), group (g), fader (faderSpec(), Fader::Direction::vertical)
{
    setOpaque (true);
    addAndMakeVisible (fader);
    addAndMakeVisible (pan);

    fader.onBegin = [this] { workspace.selection.hasTrack (channel) ? void() : workspace.selectTrack (channel); group.beginChange ("Level of " + channelName()); };
    fader.onChange = [this] (double db) { group.setLevel (channel, db); };
    pan.onBegin = [this] { group.beginChange ("Pan of " + channelName()); };
    pan.onChange = [this] (double v) { group.setPan (channel, v); };
    fader.onEnd = pan.onEnd = [this] (bool shouldKeep) { group.endChange (shouldKeep); };

    const auto menuFor = [this] (ValueControl& control, const char* property)
    {
        control.onMenu = [this, &control, property]
        {
            juce::PopupMenu menu;
            menu.addItem ("Type value", [&control] { control.showEditor(); });
            menu.addItem ("Show automation", [this, property] { if (workspace.onShowAutomation) workspace.onShowAutomation ({ channelRef (channel), property }); });
            addKnobTo (menu, workspace, { channelRef (channel), property });
            menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (180).withStandardItemHeight (24));
        };
    };

    menuFor (fader, "vol");
    menuFor (pan, "pan");
    update();
}

juce::String MixerStrip::channelName() const
{
    const auto* t = workspace.scene.track (channel);
    return t != nullptr ? t->name : juce::String (isMaster() ? "Master" : "");
}

void MixerStrip::setWidthMode (StripWidth w)
{
    if (std::exchange (widthMode, w) != w) resized();
}

void MixerStrip::update()
{
    showValues();
    fader.setTitle (channelName() + ", level");
    pan.setTitle (channelName() + ", pan");
    scrollSlots (0);
    scrollSends (0);
    repaint();
}

/** While one is held it shows what the hand does. */
void MixerStrip::showValues()
{
    const auto now = ChannelValues::now (workspace, channel);
    const std::pair before (fader.getValue(), pan.getValue());
    fader.setAutomated (now.hasLevelCurve);
    pan.setAutomated (now.hasPanCurve);
    if (! fader.isMouseButtonDown() || ! now.hasLevelCurve) fader.setValue (juce::jlimit (-100.0, 6.0, now.volume));
    if (! isMaster() && (! pan.isMouseButtonDown() || ! now.hasPanCurve)) pan.setValue (now.pan);
    if (before == std::pair (fader.getValue(), pan.getValue())) return;
    const auto l = layout();
    repaint (l.level);
    repaint (l.pan);
}

void MixerStrip::resized()
{
    const auto l = layout();
    const int wide = widthMode == StripWidth::narrow ? Fader::capWidth : 26;
    fader.setBounds (l.fader.withWidth (wide).translated (widthMode == StripWidth::narrow ? 1 : 5, 0));
    pan.setVisible (! l.pan.isEmpty() && ! isMaster());
    pan.setBounds (widthMode == StripWidth::narrow ? l.pan.withSizeKeepingCentre (26, 28) : l.pan.withWidth (26).translated (1, 0));
    scrollSlots (0);
    scrollSends (0);
    repaint();
}

juce::Rectangle<int> MixerStrip::meterArea() const
{
    const auto travel = layout().meterTravel();
    if (isMaster()) return travel.withX (fader.getRight() + 8).withWidth (37);
    if (widthMode == StripWidth::narrow) return travel.withX (fader.getRight() + 3).withWidth (7);
    return travel.withX (fader.getRight() + 5).withWidth (11);
}

juce::Rectangle<int> MixerStrip::toggleArea (Part part) const
{
    if (isMaster()) return {};

    // Narrow strips have no room for a third. Groups can't be recorded, but keep the place so
    // that the others stay in line.
    const bool hasArm = widthMode != StripWidth::narrow;
    const auto* t = workspace.scene.track (channel);
    if (part == Part::arm && (! hasArm || t == nullptr || t->isGroup)) return {};

    const auto area = layout().toggles;
    const int count = hasArm ? 3 : 2, width = juce::jmin (24, area.getWidth() / count);
    const int place = part == Part::arm ? 0 : part == Part::mute ? count - 2 : count - 1;
    return area.withWidth (width).translated (place * width, 0);
}

void MixerStrip::scrollSlots (int by)
{
    const int last = juce::jmax (0, slotRows() - layout().visibleSlots);
    const int next = juce::jlimit (0, last, firstSlot + by);
    if (std::exchange (firstSlot, next) != next) repaint();
}

void MixerStrip::rename()
{
    if (onRename && ! isMaster()) onRename (channel);
}

//==============================================================================
MixerStrip::Place MixerStrip::find (juce::Point<int> p) const
{
    const auto l = layout();
    for (auto part : { Part::arm, Part::mute, Part::solo }) if (toggleArea (part).contains (p)) return { part };
    if (l.name.contains (p)) return { Part::name };
    if (l.level.contains (p)) return { Part::level };
    if (l.peak.contains (p) || meterArea().withTop (l.fader.getY()).contains (p)) return { Part::peak };

    if (l.slots.contains (p))
    {
        const int row = (p.y - l.slots.getY()) / StripLayout::slotStep, index = firstSlot + row;
        if (index < (int) devices().size()) return { p.x < l.slots.getX() + 16 ? Part::power : Part::slot, index };
        if (index == (int) devices().size()) return { Part::add, index };
    }

    if (l.sends.contains (p) && ! isMaster())
    {
        const int row = firstSend + (p.y - l.sends.getY()) / StripLayout::sendStep;
        if (const int to = receiverAt (row); to != 0 && to != channel) return { Part::send, row };
        if (row == (int) workspace.scene.receivers().size()) return { Part::addSend, row };
    }

    if (l.output.contains (p) && ! isMaster()) return { Part::output };

    return {};
}

int MixerStrip::insertionAt (juce::Point<int> p) const
{
    const auto slots = layout().slots;
    const int row = slots.isEmpty() ? 0 : juce::jlimit (0, layout().visibleSlots, (p.y - slots.getY() + StripLayout::slotStep / 2) / StripLayout::slotStep);
    return juce::jlimit (0, (int) devices().size(), firstSlot + row);
}

void MixerStrip::showInsertion (int index)
{
    if (std::exchange (insertion, index) != index) repaint (layout().slots.expanded (2, 4));
}

void MixerStrip::setHovered (Place now)
{
    if (std::exchange (hovered, now) == now) return;
    repaint (layout().slots.expanded (1));
    repaint (layout().toggles);
    repaint (layout().sends.expanded (1));
    repaint (layout().output);
}

void MixerStrip::mouseMove (const juce::MouseEvent& e)      { setHovered (find (e.getPosition())); }
void MixerStrip::mouseExit (const juce::MouseEvent&)        { setHovered ({}); }

void MixerStrip::mouseDown (const juce::MouseEvent& e)
{
    pressed = find (e.getPosition());
    isDraggingSlot = false;
    const bool isDevice = pressed.part == Part::slot || pressed.part == Part::power;
    const int device = isDevice ? devices()[(std::size_t) pressed.slot].number : 0;

    if (e.mods.isPopupMenu())
    {
        if (workspace.selection.track() != channel) workspace.selectTrack (channel);
        pressed = {};

        if (device != 0)
        {
            workspace.selection.setDevice (device);
            showDeviceMenu (workspace, device);
        }
        else if (const auto over = find (e.getPosition()); over.part == Part::arm)
        {
            showSourceMenu (workspace, channel);
        }
        else if (over.part == Part::send)
        {
            showSendMenu (receiverAt (over.slot));
        }
        else if (! isMaster())
        {
            showTrackMenu (workspace, *this, channel, [this] { rename(); });
        }

        return;
    }

    switch (pressed.part)
    {
        case Part::mute:    return group.toggle (*this, false);
        case Part::solo:    return group.toggle (*this, true);
        case Part::arm:     return workspace.recording.setArmed (channel, ! workspace.recording.isArmed (channel));
        case Part::power:   return toggleDevice (workspace, device);

        case Part::peak:
            if (e.mods.isAltDown()) workspace.levels.clearAllHighest(); else workspace.levels.clearHighest (channel);
            return showLevels();

        case Part::send:
            if (e.mods.isAltDown())
            {
                group.beginChange ("Send level");
                group.setSend (channel, receiverAt (pressed.slot), 0.0);
                group.endChange (true);
                pressed = {};
            }
            else
            {
                sendDrag.begin (LevelScale::fractionOf (sendLevelAt (pressed.slot)));
            }
            break;

        case Part::slot:
        case Part::add:
        case Part::addSend:
        case Part::output:
        case Part::name:
        case Part::level:
        case Part::none:    break;
    }

    if (e.mods.isCommandDown() && device == 0)                      workspace.selection.toggleTrack (channel);
    else if (e.mods.isShiftDown() && workspace.selection.track() != 0) selectUpTo();
    else if (workspace.selection.track() != channel || workspace.selection.tracks().size() > 1) workspace.selectTrack (channel);
    if (device != 0) workspace.selection.setDevice (device);
}

void MixerStrip::selectUpTo()
{
    std::vector<int> range;
    bool isInside = false;

    for (auto& t : workspace.scene.trackList())
    {
        const bool isEnd = t.number == channel || t.number == workspace.selection.track();
        if (isInside || isEnd) range.push_back (t.number);
        if (isEnd) isInside = ! isInside && channel != workspace.selection.track();
    }

    workspace.selection.setTracks (std::move (range), workspace.selection.track());
}

void MixerStrip::mouseDrag (const juce::MouseEvent& e)
{
    if (pressed.part == Part::mute || pressed.part == Part::solo)
    {
        if (auto* over = group.stripAt (e.getScreenPosition())) group.toggle (*over, pressed.part == Part::solo);
    }
    else if (pressed.part == Part::send)
    {
        dragSend (e);
    }
    else if (pressed.part == Part::slot && (isDraggingSlot || isRealDrag (e)) && pressed.slot < (int) devices().size())
    {
        isDraggingSlot = true;
        setMouseCursor (e.mods.isAltDown() ? juce::MouseCursor::CopyingCursor : juce::MouseCursor::DraggingHandCursor);
        group.dragSlot (devices()[(std::size_t) pressed.slot].number, e.getScreenPosition());
    }
}

void MixerStrip::mouseUp (const juce::MouseEvent& e)
{
    const auto was = std::exchange (pressed, {});
    setMouseCursor (juce::MouseCursor::NormalCursor);
    if (was.part == Part::mute || was.part == Part::solo) return group.endChange (true);

    // The last steps may delete this strip or cover it with another view.
    if (std::exchange (isDraggingSlot, false)) return group.dropSlot (e.mods);
    if (std::exchange (isDraggingSend, false)) return group.endChange (true);
    if (was != find (e.getPosition())) return;
    if (was.part == Part::addSend) return showNewSendMenu();
    if (was.part == Part::output) return showOutputMenu();
    if (was.part == Part::add) return servicesOf (*this).pick ({ .what = PickerRequest::What::effect, .track = channel, .from = localAreaToGlobal (layout().slot (was.slot - firstSlot)) });
    if (was.part == Part::slot) openDevice (workspace, devices()[(std::size_t) was.slot].number);
}

void MixerStrip::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto part = find (e.getPosition()).part;
    if (part == Part::name) rename();
    if (part == Part::level) fader.showEditor();
}

void MixerStrip::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const bool canScroll = layout().slots.contains (e.getPosition()) && slotRows() > layout().visibleSlots;
    if (layout().sends.contains (e.getPosition()) && (int) workspace.scene.receivers().size() >= StripLayout::visibleSends && ! e.mods.isShiftDown() && wheel.deltaY != 0.0f)
        return scrollSends (wheel.deltaY > 0 ? -1 : 1);
    if (canScroll && std::abs (wheel.deltaY) > std::abs (wheel.deltaX) && ! e.mods.isShiftDown()) return scrollSlots (wheel.deltaY > 0 ? -1 : 1);
    juce::Component::mouseWheelMove (e, wheel);
}

//==============================================================================
Hint MixerStrip::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const auto over = find (p);
    const auto name = channelName();

    switch (over.part)
    {
        case Part::mute:    return { name + ", mute", { { "Click", "Switch" }, { "Drag", "Several tracks" }, { "M", "Shortcut" } } };
        case Part::solo:    return { name + ", solo", { { "Click", "Switch" }, { "Drag", "Several tracks" }, { "S", "Shortcut" } } };
        case Part::arm:     return { name + (workspace.recording.isArmed (channel) ? ", ready to record" : ", record"),
                                     { { "Click", workspace.recording.isArmed (channel) ? "Don't record" : "Get ready to record" }, { "Right click", "Choose the input" } } };
        case Part::add:     return { name + ", inserts", { { "Click", "Add a device" } } };
        case Part::power:   return { displayName (devices()[(std::size_t) over.slot]), { { "Click", devices()[(std::size_t) over.slot].isActive ? "Turn off" : "Turn on" } } };
        case Part::addSend: return { name + ", sends", { { "Click", "Send to another track" } } };
        case Part::output:  return { name + ", output", { { "Click", "Choose a group or the master" } } };
        case Part::level:   return { name + ", level", { { "Double click", "Type" } } };
        case Part::peak:    return { name + ", highest peak", { { "Click", "Clear" }, { "Alt click", "Clear all" } } };
        case Part::send:
        {
            const auto* to = workspace.scene.track (receiverAt (over.slot));
            return { name + ", send to " + (to != nullptr ? to->name : juce::String()), { { "Drag", "Level" }, { "Shift drag", "Fine" }, { "Alt click", "0 dB" }, { "Right click", "Menu" } } };
        }

        case Part::slot:
            return { displayName (devices()[(std::size_t) over.slot]),
                     { { "Click", "Open" }, { "Drag", "Move" }, { "Alt drag", "Copy" }, { "Right click", "Menu" } } };
        case Part::name:
        case Part::none:    break;
    }

    if (isMaster()) return { name, { { "Click", "Select" } } };
    return { name, { { "Click", "Select" }, { "Ctrl click", "Add to selection" }, { "Double click", "Rename" }, { "Right click", "Menu" } } };
}
}
