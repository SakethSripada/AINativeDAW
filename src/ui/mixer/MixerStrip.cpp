#include "MixerStrip.h"
#include "MasterPanel.h"
#include "ui/devices/DeviceActions.h"
#include "ui/support/ChannelValues.h"
#include "ui/support/KnobMenu.h"
#include "ui/support/PointerMenu.h"
#include "ui/support/Prompt.h"
#include "ui/support/TrackMenu.h"
#include "ui/support/WindowServices.h"

/** Layout and pointer handling of a strip. MixerStripPaint.cpp draws it. */
namespace daw::ui
{
namespace
{
ValueSpec faderSpec()
{
    auto s = ValueSpec::level ("Level");
    s.detent = 0.0;
    s.resetsOnDoubleClick = true;
    return s;
}

ValueSpec widthSpec()
{
    ValueSpec s;
    s.name = "Stereo width";
    s.range = { 0.0, 200.0, 1.0 };
    s.initial = 100.0;
    s.detent = 100.0;
    s.print = [] (double v) { return juce::String (juce::roundToInt (v)) + "%"; };
    return s;
}
}

MixerStrip::MixerStrip (Workspace& w, StripGroup& g, int number) : channel (number), workspace (w), group (g), fader (faderSpec(), Fader::Direction::vertical), stereoWidth (widthSpec(), Knob::Size::strip, true)
{
    setOpaque (true);
    addAndMakeVisible (fader);
    addAndMakeVisible (pan);
    addAndMakeVisible (stereoWidth);

    fader.onBegin = [this]
    {
        // Not for a value that was typed: the click that ends it may have selected another strip.
        if (fader.isMouseButtonDown() && ! workspace.selection.hasTrack (channel)) workspace.selectTrack (channel);
        group.beginChange (showsSendLevel() ? juce::String ("Send level") : "Level of " + channelName());
    };
    fader.onChange = [this] (double db) { showsSendLevel() ? group.setSend (channel, group.sendOnFaders(), db) : group.setLevel (channel, db); };
    pan.onBegin = [this] { group.beginChange ("Pan of " + channelName()); };
    pan.onChange = [this] (double v) { group.setPan (channel, v); };
    stereoWidth.onBegin = [this] { group.beginChange ("Stereo width of " + channelName()); };
    stereoWidth.onChange = [this] (double v) { group.setStereoWidth (channel, v); };
    fader.onEnd = pan.onEnd = stereoWidth.onEnd = [this] (bool shouldKeep) { group.endChange (shouldKeep); };

    const auto menuFor = [this] (ValueControl& control, const char* property)
    {
        control.onMenu = [this, &control, property]
        {
            juce::PopupMenu menu;
            menu.addItem ("Type value", [&control] { control.showEditor(); });
            menu.addItem ("Show automation", [this, property] { if (workspace.onShowAutomation) workspace.onShowAutomation ({ channelRef (channel), property }); });
            addKnobTo (menu, workspace, { channelRef (channel), property });
            menu.showMenuAsync (menuAtPointer().withDeletionCheck (*this).withMinimumWidth (180).withStandardItemHeight (24));
        };
    };

    menuFor (fader, "vol");
    menuFor (pan, "pan");
    update();
}

StripLayout MixerStrip::layout() const
{
    StripLayout l (getLocalBounds(), widthMode(), group.rows());
    if (isMaster()) l.giveSendsToSlots ((int) workspace.scene.devicesOn (channel).size(), MasterPanel::height);
    return l;
}

juce::String MixerStrip::channelName() const
{
    const auto* t = workspace.scene.track (channel);
    return t != nullptr ? t->name : juce::String (isMaster() ? "Master" : "");
}

bool MixerStrip::isGroupFolded() const
{
    const auto* t = workspace.scene.track (channel);
    return t != nullptr && t->isGroup && group.isFolded (channel);
}

double MixerStrip::shownLevel() const
{
    if (showsSendLevel())
    {
        const auto* send = sendTo (group.sendOnFaders());
        return send != nullptr ? send->level : -100.0;
    }

    const auto* t = workspace.scene.track (channel);
    return t != nullptr ? t->volume : workspace.scene.masterVolume();
}

void MixerStrip::update()
{
    showValues();
    fader.setTitle (channelName() + (showsSendLevel() ? ", send level" : ", level"));
    fader.setEnabled (! showsSendLevel() || channel != group.sendOnFaders());
    if (const auto* t = workspace.scene.track (channel)) stereoWidth.setValue (t->width);
    pan.setTitle (channelName() + ", pan");
    stereoWidth.setTitle (channelName() + ", stereo width");

    // A meter that stays keeps what it has drawn.
    std::vector<SlotMeter> meters;
    for (auto& d : devices())
    {
        if (! d.showsReduction) continue;
        const auto same = std::find_if (slotMeters.begin(), slotMeters.end(), [&] (auto& m) { return m.device == d.number; });
        if (same != slotMeters.end()) meters.push_back (*same); else meters.push_back ({ d.number, {}, 0 });
    }
    slotMeters = std::move (meters);

    scrollSlots (0);
    repaint();
}

/** While one is held it shows what the hand does. */
void MixerStrip::showValues()
{
    const auto now = ChannelValues::now (workspace, channel);
    const std::pair before (fader.getValue(), pan.getValue());
    const bool isAutomated = now.hasLevelCurve && ! showsSendLevel();
    fader.setAutomated (isAutomated);
    pan.setAutomated (now.hasPanCurve);
    if (! fader.isMouseButtonDown() || ! isAutomated) fader.setValue (juce::jlimit (-100.0, 6.0, showsSendLevel() ? shownLevel() : now.volume));
    if (! isMaster() && (! pan.isMouseButtonDown() || ! now.hasPanCurve)) pan.setValue (now.pan);
    if (before == std::pair (fader.getValue(), pan.getValue())) return;
    const auto l = layout();
    repaint (l.level);
    repaint (l.pan);
}

void MixerStrip::resized()
{
    const auto l = layout();
    fader.setBounds (l.fader.withWidth (isNarrow() ? Fader::capWidth : 26).translated (isNarrow() ? 1 : 5, 0));

    // A wide strip has both knobs. Others have the one that the row is for now.
    const bool hasKnobs = ! l.pan.isEmpty() && ! isMaster(), hasBoth = widthMode() == StripWidth::wide;
    const auto place = isNarrow() ? l.pan.withSizeKeepingCentre (26, 28) : l.pan.withWidth (26).translated (1, 0);
    pan.setVisible (hasKnobs && (hasBoth || ! group.choices().turnsWidth));
    pan.setBounds (place);
    stereoWidth.setVisible (hasKnobs && (hasBoth || group.choices().turnsWidth));
    stereoWidth.setBounds (hasBoth ? place.translated (l.pan.getWidth() / 2 - 3, 0) : place);
    scrollSlots (0);
    repaint();
}

juce::Rectangle<int> MixerStrip::meterArea() const
{
    const auto travel = layout().meterTravel();
    if (isMaster()) return travel.withX (fader.getRight() + 5).withWidth (21);
    if (isNarrow()) return travel.withX (fader.getRight() + 3).withWidth (7);
    return travel.withX (fader.getRight() + 5).withWidth (11);
}

juce::Rectangle<int> MixerStrip::foldArea() const
{
    const auto* t = workspace.scene.track (channel);
    return t != nullptr && t->isGroup ? layout().name.removeFromRight (isNarrow() ? 10 : 14) : juce::Rectangle<int>();
}

juce::Rectangle<int> MixerStrip::sourceArea (int row) const
{
    return layout().slot (row).removeFromRight (isNarrow() ? 9 : 12);
}

juce::Rectangle<int> MixerStrip::toggleArea (Part part) const
{
    if (isMaster()) return {};

    // Narrow strips have no room for a third. Groups can't be recorded, but the others stay in
    // line.
    const bool hasArm = ! isNarrow();
    const auto* t = workspace.scene.track (channel);
    if (part == Part::arm && (! hasArm || t == nullptr || t->isGroup)) return {};

    const auto area = layout().toggles;
    const int count = hasArm ? 3 : 2, width = juce::jmin (24, area.getWidth() / count);
    const int place = part == Part::mute ? 0 : part == Part::solo ? 1 : 2;       // as in the song
    return area.withWidth (width).translated (place * width, 0);
}

void MixerStrip::scrollSlots (int by)
{
    const int last = juce::jmax (0, (int) devices().size() - layout().visibleSlots);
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
    if (foldArea().contains (p)) return { Part::fold };
    if (l.name.contains (p)) return { Part::name };
    if (l.level.contains (p)) return { Part::level };
    if (l.peak.contains (p) || meterArea().withTop (l.fader.getY()).contains (p)) return { Part::peak };

    if (l.slots.contains (p))
    {
        const int row = (p.y - l.slots.getY()) / StripLayout::slotStep, index = firstSlot + row;
        if (index >= (int) devices().size()) return {};
        if (p.x < l.slots.getX() + 16) return { Part::power, index };
        return { devices()[(std::size_t) index].listensTo != 0 && sourceArea (row).contains (p) ? Part::source : Part::slot, index };
    }

    if (l.addSlot.contains (p)) return { Part::add };
    if (l.addSend.contains (p) && ! isMaster()) return { Part::addSend };

    if (l.sends.contains (p) && ! isMaster())
    {
        const int row = group.firstSend() + (p.y - l.sends.getY()) / StripLayout::sendStep;
        if (const int to = receiverAt (row); to != 0 && to != channel) return { Part::send, row };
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
    if (std::exchange (insertion, index) != index) repaint (layout().slots.getUnion (layout().addSlot).expanded (2, 4));
}

void MixerStrip::setHovered (Place now)
{
    if (std::exchange (hovered, now) == now) return;
    const auto l = layout();
    for (auto area : { l.slots, l.addSlot, l.sends, l.addSend, l.toggles, l.output, l.level, foldArea() }) repaint (area.expanded (1));
}

void MixerStrip::mouseMove (const juce::MouseEvent& e)      { setHovered (find (e.getPosition())); }
void MixerStrip::mouseExit (const juce::MouseEvent&)        { setHovered ({}); }

void MixerStrip::mouseDown (const juce::MouseEvent& e)
{
    group.beginPress();
    pressed = find (e.getPosition());
    isDraggingSlot = false;
    const bool isDevice = pressed.part == Part::slot || pressed.part == Part::power || pressed.part == Part::source;
    const int device = isDevice ? devices()[(std::size_t) pressed.slot].number : 0;

    if (e.mods.isPopupMenu())
    {
        if (! workspace.selection.hasTrack (channel) && workspace.selection.track() != channel) workspace.selectTrack (channel);
        pressed = {};

        if (device != 0)
        {
            workspace.selection.setDevice (device);
            showDeviceMenu (workspace, device, this);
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
            showTrackMenu (workspace, *this, channel, [safe = juce::Component::SafePointer (this)] { if (safe != nullptr) safe->rename(); });
        }

        return;
    }

    // What acts on every selected strip leaves the selection alone.
    const bool isForAll = pressed.part == Part::send || pressed.part == Part::addSend || pressed.part == Part::level;

    switch (pressed.part)
    {
        case Part::mute:    return group.toggle (*this, false);
        case Part::solo:    return group.toggle (*this, true);
        case Part::arm:     return workspace.recording.setArmed (channel, ! workspace.recording.isArmed (channel));
        case Part::power:   return toggleDevice (workspace, device);
        case Part::fold:    return group.setFolded (channel, ! group.isFolded (channel));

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
                const auto* send = sendTo (receiverAt (pressed.slot));
                sendDrag.begin (LevelScale::fractionOf (send != nullptr ? send->level : -100.0));
            }
            break;

        case Part::slot:
        case Part::source:
        case Part::add:
        case Part::addSend:
        case Part::output:
        case Part::name:
        case Part::level:
        case Part::none:    break;
    }

    if (isForAll && workspace.selection.hasTrack (channel)) return;
    if (e.mods.isCommandDown() && device == 0)                      workspace.selection.toggleTrack (channel);
    else if (e.mods.isShiftDown() && workspace.selection.track() != 0) selectUpTo();
    else if (workspace.selection.track() != channel || workspace.selection.tracks().size() > 1) workspace.selectTrack (channel);
    if (device != 0) workspace.selection.setDevice (device);
}

void MixerStrip::selectUpTo()
{
    std::vector<int> range;
    bool isInside = false;

    for (int number : group.shownTracks())
    {
        const bool isEnd = number == channel || number == workspace.selection.track();
        if (isInside || isEnd) range.push_back (number);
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
    if (was.part == Part::add) return addDeviceHere();
    if (was.part == Part::level) return fader.showEditor();
    if (was.part == Part::source) return showListenMenu (workspace, devices()[(std::size_t) was.slot].number);
    if (was.part == Part::slot) openDevice (workspace, devices()[(std::size_t) was.slot].number);
}

void MixerStrip::addDeviceHere()
{
    servicesOf (*this).pick ({ .what = PickerRequest::What::effect, .track = channel, .keepsView = true, .from = localAreaToGlobal (layout().addSlot) });
}

void MixerStrip::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (find (e.getPosition()).part == Part::name) rename();
}

void MixerStrip::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const auto l = layout();
    const bool isDownward = std::abs (wheel.deltaY) > std::abs (wheel.deltaX) && ! e.mods.isShiftDown();
    const int by = wheel.deltaY > 0 ? -1 : 1;
    if (isDownward && l.sends.contains (e.getPosition()) && (int) workspace.scene.receivers().size() > l.visibleSends) return group.scrollSends (by);
    if (isDownward && l.slots.contains (e.getPosition()) && (int) devices().size() > l.visibleSlots) return scrollSlots (by);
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
        case Part::fold:    return { name, { { "Click", group.isFolded (channel) ? "Show its tracks" : "Hide its tracks" } } };
        case Part::add:     return { name + ", inserts", { { "Click", "Add an effect" } } };
        case Part::power:   return { displayName (devices()[(std::size_t) over.slot]), { { "Click", devices()[(std::size_t) over.slot].isActive ? "Turn off" : "Turn on" } } };
        case Part::addSend: return { name + ", sends", { { "Click", "Add a return, or send to another track" } } };
        case Part::output:  return { name + ", output", { { "Click", "Choose a group or the master" } } };
        case Part::level:   return { name + ", level", { { "Click", "Type" } } };
        case Part::peak:    return { name + (workspace.levels.track (channel).hasClipped ? ", clipped, highest peak" : ", highest peak"), { { "Click", "Clear" }, { "Alt click", "Clear all" } } };
        case Part::send:
        {
            const auto* to = workspace.scene.track (receiverAt (over.slot));
            return { name + ", send to " + (to != nullptr ? to->name : juce::String()), { { "Drag", "Level" }, { "Shift drag", "Fine" }, { "Alt click", "0 dB" }, { "Right click", "Menu" } } };
        }

        case Part::source:
        {
            const auto* source = workspace.scene.track (devices()[(std::size_t) over.slot].listensTo);
            return { displayName (devices()[(std::size_t) over.slot]) + " listens to " + (source != nullptr ? source->name : juce::String()), { { "Click", "Choose the sidechain" } } };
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
