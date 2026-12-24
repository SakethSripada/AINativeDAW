#include "StepsCanvas.h"
#include "ui/browser/Placing.h"
#include "ui/support/TimeText.h"
#include "ui/support/WindowServices.h"
#include "ui/support/timeline/OwnDrag.h"

/** Pointer handling of the step rows. StepsCanvas.cpp draws them. */
namespace daw::ui
{
int StepsCanvas::pitchFor (const Row& row) const
{
    if (row.pitch) return *row.pitch;

    // A row keeps the pitch it already plays; a new one starts at the root of its track's sound.
    const auto* p = pattern();
    if (const auto lane = p->notes.find (row.track); lane != p->notes.end() && ! lane->second.empty()) return lane->second.front().pitch;
    const auto* t = workspace.scene.track (row.track);
    return t != nullptr ? t->root : 60;
}

void StepsCanvas::setRow (const Row& row, const juce::String& label, NoteList list)
{
    const auto lane = pattern()->notes.find (row.track);
    if (lane != pattern()->notes.end()) list = steps::withPitch (lane->second, row.pitch, std::move (list));
    setNotes (workspace, shown.pattern(), label, { { row.track, std::move (list) } });
}

void StepsCanvas::mouseDown (const juce::MouseEvent& e)
{
    if (timeline.current() != nullptr) return;
    pressed = hovered = spotAt (e.getPosition());

    if (pressed.part == Part::add)
    {
        const auto from = localAreaToGlobal (boundsOf (pressed.row).withWidth (headerWidth));
        return servicesOf (*this).pick ({ .what = PickerRequest::What::drum, .track = pattern()->owner, .from = from });
    }

    if (pressed.row < 0) return;
    const auto& row = rows[(std::size_t) pressed.row];
    const auto* t = workspace.scene.track (row.track);
    if (t == nullptr) return;
    if (pressed.part != Part::mute) workspace.selection.setTrack (row.track);

    switch (pressed.part)
    {
        case Part::mute:
            workspace.setProperty (trackRef (row.track), "mute", t->mute ? "off" : "on");
            break;

        case Part::name:
            if (e.mods.isPopupMenu()) showMenu (pressed.row);
            break;

        case Part::pan:
        case Part::level:
        {
            const bool isPan = pressed.part == Part::pan;
            if (e.mods.isAltDown()) { workspace.setProperty (trackRef (row.track), isPan ? "pan" : "vol", "0"); break; }
            edit = Edit::knob;
            knobDrag.begin (isPan ? panSpec.range.convertTo0to1 (t->pan) : levelSpec.range.convertTo0to1 (juce::jlimit (-100.0, 6.0, t->volume)));
            knob.emplace (workspace, (isPan ? "Pan of " : "Level of ") + t->name);
            break;
        }

        case Part::cell:
        {
            if (row.isMelodic) break;
            const auto& cell = row.cells[(std::size_t) pressed.step];
            const auto& list = pattern()->notes;
            const auto lane = list.find (row.track);

            if (e.mods.isShiftDown() && cell.count > 0)
            {
                setRow (row, "Repeats", steps::withRepeats (steps::atPitch (lane->second, row.pitch), pressed.step, layout.step, steps::nextRepeat (cell.count)));
                break;
            }

            startVelocity = cell.velocity;
            edit = e.mods.isPopupMenu() ? Edit::erase : e.mods.isAltDown() && cell.count > 0 ? Edit::velocity : cell.count > 0 ? Edit::erase : Edit::paint;
            notes.emplace (workspace, shown.pattern(), edit == Edit::paint ? "Add steps" : edit == Edit::erase ? "Clear steps" : "Step velocity");
            edited.clear();
            if (edit == Edit::paint) workspace.transport.audition (row.track, pitchFor (row), 100);
            if (edit != Edit::velocity) applyTo (pressed);
            break;
        }

        case Part::none:
        case Part::add: break;
    }

    repaint();
    if (edit == Edit::none) return;

    // Painting goes through every place on the way, and values need only the last one of a frame.
    using Edges = CanvasDrag::Edges;
    const bool isPainting = edit == Edit::paint || edit == Edit::erase;
    const auto drag = [this] (const juce::MouseEvent& at) { dragTo (at); };
    timeline.press (std::make_unique<OwnDrag> (OwnDrag::Parts { drag,
        [this] { if (notes) notes->commit(); if (knob) knob->commit(); endDrag(); },
        [this] { endDrag(); },
        [isPainting] { return isPainting ? Edges::both : Edges::none; },
        isPainting ? std::function<void (const juce::MouseEvent&)> (drag) : nullptr }), e);
}

void StepsCanvas::mouseDrag (const juce::MouseEvent& e)     { timeline.drag (e); }

void StepsCanvas::applyTo (const Spot& spot)
{
    if (spot.part != Part::cell || rows[(std::size_t) spot.row].isMelodic) return;
    const auto& row = rows[(std::size_t) spot.row];
    auto& lane = edited.try_emplace (row.track, notes->notesBefore (row.track)).first->second;
    const bool isOn = spot.step < (int) row.cells.size() && row.cells[(std::size_t) spot.step].count > 0;

    auto ofRow = steps::atPitch (lane, row.pitch);
    if (edit == Edit::paint && ! isOn) ofRow = steps::with (std::move (ofRow), spot.step, layout.step, pitchFor (row), 100);
    else if (edit == Edit::erase && isOn) ofRow = steps::without (std::move (ofRow), spot.step, layout.step);
    else return;
    lane = steps::withPitch (lane, row.pitch, std::move (ofRow));

    if (const auto status = notes->update (edited); ! status) workspace.report (status.error());
}

void StepsCanvas::dragTo (const juce::MouseEvent& e)
{
    if (edit == Edit::knob && knob)
    {
        e.source.enableUnboundedMouseMovement (true);
        const bool isPan = pressed.part == Part::pan;
        const auto& spec = isPan ? panSpec : levelSpec;
        const auto value = spec.range.convertFrom0to1 (knobDrag.move ((e.mouseDownPosition.y - e.position.y) / spec.travel, e.mods.isShiftDown()));
        (void) knob->update ({ { trackRef (rows[(std::size_t) pressed.row].track), isPan ? "pan" : "vol", juce::String (value, 2).toStdString() } });
    }
    else if (edit == Edit::velocity)
    {
        const auto& row = rows[(std::size_t) pressed.row];
        const int velocity = juce::jlimit (1, 127, startVelocity - e.getDistanceFromDragStartY());
        const auto& before = notes->notesBefore (row.track);
        (void) notes->update ({ { row.track, steps::withPitch (before, row.pitch, steps::withVelocity (steps::atPitch (before, row.pitch), pressed.step, layout.step, velocity)) } });
    }
    else if (edit == Edit::paint || edit == Edit::erase)
    {
        // Fast movement can skip cells, so the ones between are filled in.
        const auto from = hovered.part == Part::cell && hovered.row >= 0 ? hovered : pressed;
        const auto to = spotAt (e.getPosition());

        if (to.part == Part::cell && from.row == to.row)
            for (int i = juce::jmin (from.step, to.step); i <= juce::jmax (from.step, to.step); ++i) applyTo ({ to.row, Part::cell, i });
        else
            applyTo (to);

        if (to.part == Part::cell) hovered = to;
    }
}

void StepsCanvas::mouseUp (const juce::MouseEvent& e)
{
    const bool wasClick = e.mouseWasClicked() && timeline.current() == nullptr;
    timeline.release (e);

    if (wasClick && pressed.part == Part::cell && ! e.mods.isAnyModifierKeyDown() && pressed.row < (int) rows.size()
         && rows[(std::size_t) pressed.row].isMelodic)
        workspace.open ({ .view = View::notes });

    pressed = {};
    hovered = spotAt (e.getPosition());
    repaint();
}

void StepsCanvas::endDrag()
{
    notes.reset();
    knob.reset();
    edit = Edit::none;
}

bool StepsCanvas::cancelDrag()
{
    if (! timeline.cancel()) return false;
    pressed = {};
    repaint();
    return true;
}

void StepsCanvas::mouseMove (const juce::MouseEvent& e)
{
    const auto now = spotAt (e.getPosition());
    if (now == hovered) return;
    repaint (boundsOf (juce::jmax (0, hovered.row)));
    hovered = now;
    repaint (boundsOf (juce::jmax (0, hovered.row)));
}

void StepsCanvas::mouseExit (const juce::MouseEvent&)
{
    if (edit != Edit::none) return;
    if (const auto left = std::exchange (hovered, Spot {}); left.row >= 0) repaint (boundsOf (left.row));
}

void StepsCanvas::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto spot = spotAt (e.getPosition());
    if (spot.part == Part::name && onRename) onRename (rows[(std::size_t) spot.row].track);
}

void StepsCanvas::showMenu (int index)
{
    const auto row = rows[(std::size_t) index];
    const int track = row.track, pitch = pitchFor (row);
    const auto length = pattern()->length;
    const auto lane = pattern()->notes.find (track);
    const NoteList list = lane != pattern()->notes.end() ? steps::atPitch (lane->second, row.pitch) : NoteList();

    juce::PopupMenu menu;
    for (int every : { 1, 2, 4, 8 })
        menu.addItem (every == 1 ? juce::String ("Fill every step") : "Fill every " + juce::String (every) + " steps",
                      [this, row, pitch, every, length] { setRow (row, "Fill steps", steps::filled (every, layout.step, length, pitch, 100)); });

    menu.addSeparator();
    menu.addItem ("Shift left", ! list.empty(), false,  [this, row, list, length] { setRow (row, "Shift steps", steps::rotated (list, -layout.step, length)); });
    menu.addItem ("Shift right", ! list.empty(), false, [this, row, list, length] { setRow (row, "Shift steps", steps::rotated (list, layout.step, length)); });
    menu.addSeparator();
    menu.addItem ("Rename", [this, track] { if (onRename) onRename (track); });
    menu.addItem ("Clear", ! list.empty(), false, [this, row] { setRow (row, "Clear steps", {}); });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (180).withStandardItemHeight (24));
}

Hint StepsCanvas::hintAt (juce::Point<int> p, juce::ModifierKeys mods)
{
    const auto spot = pressed.row >= 0 && edit != Edit::paint && edit != Edit::erase ? pressed : spotAt (p);
    if (spot.part == Part::add) return { "Add a drum", {} };
    const auto* t = spot.row >= 0 && spot.row < (int) rows.size() ? workspace.scene.track (rows[(std::size_t) spot.row].track) : nullptr;
    if (t == nullptr) return { "Steps", {} };
    const auto& name = rows[(std::size_t) spot.row].name;

    switch (spot.part)
    {
        case Part::mute:    return { t->name, { { "Click", t->mute ? "Turn on" : "Turn off" } } };
        case Part::name:    return { name, { { "Click", "Select" }, { "Double click", "Rename" }, { "Right click", "Fill, shift, clear" } } };
        case Part::pan:     return { t->name + ", pan " + panSpec.print (t->pan), { { "Drag", "Pan" }, { "Shift drag", "Fine" }, { "Alt click", "Center" } } };
        case Part::level:   return { t->name + ", " + levelSpec.print (t->volume), { { "Drag", "Level" }, { "Shift drag", "Fine" }, { "Alt click", "0 dB" } } };

        case Part::cell:
        {
            const auto& row = rows[(std::size_t) spot.row];
            if (row.isMelodic) return { t->name, { { "Click", "Edit in Notes" } } };
            if (spot.step >= (int) row.cells.size()) return { name, {} };
            const auto& cell = row.cells[(std::size_t) spot.step];
            auto subject = name + ", step " + juce::String (spot.step + 1);
            if (cell.count == 0) return { subject, { { "Click", "Add" }, { "Drag", "Paint" } } };
            subject << ", velocity " << cell.velocity;
            if (mods.isShiftDown()) return { subject, { { "Click", "Repeat " + juce::String (steps::nextRepeat (cell.count)) + " times" } } };
            return { subject, { { "Click", "Clear" }, { "Alt drag", "Velocity" }, { "Shift click", "Repeats" }, { "Right drag", "Clear" } } };
        }

        case Part::add:
        case Part::none:    break;
    }

    return { name, {} };
}

std::optional<Drop> StepsCanvas::dropAt (juce::Point<int> p, const BrowserItems& items)
{
    const int row = (p.y + juce::roundToInt (scrollY)) / StepLayout::rowHeight;

    if (row < (int) rows.size())
    {
        if (rows[(std::size_t) row].pitch) return {};           // a recorded kit can't change one of its drums
        const auto* t = workspace.scene.track (rows[(std::size_t) row].track);
        const auto script = t != nullptr ? placing::onTrack (workspace, t->number, items) : std::nullopt;
        if (! script) return {};
        return Drop { boundsOf (row), describeUse (items.front(), t->name, t->isGroup), *script };
    }

    if (! canAdd()) return {};
    const auto script = placing::onNewTracks (workspace, items, pattern()->owner);
    return script ? std::optional (Drop { boundsOf ((int) rows.size()), "Add " + items.front().name + " as a new row", *script }) : std::nullopt;
}
}
