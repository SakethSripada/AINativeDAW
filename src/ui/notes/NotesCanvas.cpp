#include "NotesCanvas.h"
#include "ui/notes/NoteDrags.h"
#include "ui/support/NoteDrag.h"
#include "ui/support/TimeText.h"

namespace daw::ui
{
NotesCanvas::NotesCanvas (Workspace& w, NotesState& s)
    : workspace (w), state (s), sound (w.transport), timeline (*this, s.axis, s.scrollY, NotesState::finest, NotesState::coarsest)
{
    setOpaque (true);
    setTitle ("Note grid");
    addChildComponent (tip);
    timeline.keepPicture();
    workspace.hints.addListener (this);
}

int NotesCanvas::frame (double seconds)
{
    const auto playheadAt = [this]
    {
        const auto position = shown().pattern() != 0 && isShowing() ? workspace.positionInPattern (shown().pattern()) : std::nullopt;
        return position ? std::optional ((double) state.axis.toX (*position)) : std::nullopt;
    };

    sound.frame (seconds);
    timeline.follow (playheadAt(), workspace.transport.isPlaying());
    timeline.frame (seconds);
    moveNotes (seconds);

    const auto place = playheadAt();
    const int x = place ? juce::roundToInt (*place) : -1;
    if (x == playheadX) return x;
    repaint (playheadX - 1, 0, 4, getHeight());
    playheadX = x;
    repaint (playheadX - 1, 0, 4, getHeight());
    return x;
}

void NotesCanvas::viewMoved()
{
    setAim ({});                                        // it is where the pointer was before
    const auto moved = timeline.movePicture();
    if (! moved) return;
    if (playheadX >= 0) playheadX += moved->x;

    // The name of a note that begins before the view stays at the edge.
    if (moved->x != 0) repaint (0, 0, 48 + std::abs (moved->x), getHeight());
}

//==============================================================================
NotesCanvas::Hit NotesCanvas::hitTest (juce::Point<float> p) const
{
    const auto time = timeAt (p.x);
    const int pitch = pitchAt (p.y);
    const auto& list = notes();

    // The last one is drawn on top.
    for (auto n = list.rbegin(); n != list.rend(); ++n)
    {
        if (n->pitch != pitch || time < n->start) continue;
        const double left = state.axis.toX (n->start), right = juce::jmax (left + 3.0, state.axis.toX (n->start + n->length));
        if (p.x >= right) continue;
        const double edge = juce::jmin (8.0, (right - left) / 3.0);
        return { &*n, p.x < left + edge ? Zone::start : p.x >= right - edge ? Zone::end : Zone::body };
    }

    return {};
}

std::vector<NoteKey> NotesCanvas::notesIn (Ticks start, Ticks end, int lowest, int highest) const
{
    std::vector<NoteKey> found;
    for (auto& n : notes())
        if (n.start < end && n.start + n.length > start && n.pitch >= lowest && n.pitch <= highest) found.push_back (shown().keyOf (n));
    return found;
}

NoteList NotesCanvas::notesAlong (const NoteList& list, Place from, Place to) const
{
    const auto top = (float) state.top();
    const juce::Line<float> way ((float) state.axis.toX (from.time), from.y - top, (float) state.axis.toX (to.time), to.y - top);
    NoteList found;
    for (auto& n : list)
        if (state.rows.isShown (n.pitch) && areaOf (n).intersects (way)) found.push_back (n);
    return found;
}

Result<NewNote> NotesCanvas::newNoteAt (juce::Point<float> p, juce::ModifierKeys mods) const
{
    const auto at = std::max<Ticks> (0, timeAt (p.x));
    NewNote added;

    if (at >= shown().length())
    {
        auto growth = shown().growthTo (at);
        if (! growth) return growth.error();
        added.growth = std::move (*growth);
    }

    auto& n = added.note;
    n.start = snap::down (at, grid (mods));
    n.pitch = pitchAt (p.y);
    n.length = std::min (state.nextLength, (added.growth ? added.growth->length : shown().length()) - n.start);
    n.velocity = state.nextVelocity;
    return added;
}

//==============================================================================
std::unique_ptr<CanvasDrag> NotesCanvas::beginDrag (const juce::MouseEvent& e)
{
    if (e.mods.isMiddleButtonDown()) return timeline.makePanDrag (e);
    const auto hit = hitTest (e.position);

    if (e.mods.isPopupMenu())
    {
        // Ctrl-click on a Mac isn't a right button, and whoever does it expects a menu.
        if (state.tool != NoteTool::pointer && e.mods.isRightButtonDown())
        {
            // Two fingers that lift after scrolling can count as a tap.
            constexpr int afterScrolling = 300;
            return (e.eventTime - scrolledAt).inMilliseconds() < afterScrolling ? nullptr : makeNoteEraseDrag (*this, e);
        }

        if (hit && ! shown().isSelected (*hit.note)) workspace.selection.setNotes ({ shown().keyOf (*hit.note) });
        if (onMenu) onMenu();
        return nullptr;
    }

    if (state.tool == NoteTool::slice && ! e.mods.isCommandDown()) return makeNoteSliceDrag (*this, e);

    if (! hit)
    {
        if (state.tool == NoteTool::pointer || state.tool == NoteTool::slice || e.mods.isCommandDown())     return makeNoteMarqueeDrag (*this, e);
        return state.tool == NoteTool::paint || e.mods.isShiftDown() ? makeNotePaintDrag (*this, e) : makeNoteDrawDrag (*this, e);
    }

    const auto note = *hit.note;
    if (e.mods.isCommandDown()) return makeNoteMoveDrag (*this, note, e, true);
    if (! shown().isSelected (note)) workspace.selection.setNotes ({ shown().keyOf (note) });
    if (hit.zone == Zone::body || e.mods.isShiftDown()) return makeNoteMoveDrag (*this, note, e, false);
    return makeNoteResizeDrag (*this, note, hit.zone == Zone::end, e);
}

void NotesCanvas::mouseDown (const juce::MouseEvent& e)
{
    if (timeline.current() != nullptr || shown().pattern() == 0) return;

    if (e.getNumberOfClicks() < 2)
    {
        const auto hit = hitTest (e.position);
        pressed = hit ? std::optional (placeOf (*hit.note)) : std::nullopt;
    }

    setAim ({});
    say ({}, {});
    timeline.press (beginDrag (e), e);
    if (const auto* drag = timeline.current()) setMouseCursor (drag->cursor());
}

void NotesCanvas::mouseDrag (const juce::MouseEvent& e)      { timeline.drag (e); }

void NotesCanvas::mouseUp (const juce::MouseEvent& e)
{
    timeline.release (e);
    if (const auto hit = hitTest (e.position); hit && ! e.mods.isPopupMenu() && ! isRealDrag (e) && pressed == placeOf (*hit.note))
        workspace.hints.noteClicked (shown().keyOf (*hit.note));
    mouseMove (e);
}

void NotesCanvas::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (isRealDrag (e) || ! e.mods.isLeftButtonDown() || e.mods.isAnyModifierKeyDown() || shown().pattern() == 0) return;
    const auto hit = hitTest (e.position);

    if (hit && pressed == placeOf (*hit.note) && state.tool != NoteTool::slice)
    {
        if (onOpenValues) onOpenValues (*hit.note, areaOf (*hit.note).getSmallestIntegerContainer());
    }
    else if (! hit && ! pressed && state.tool == NoteTool::pointer)
    {
        if (const auto added = makeNoteDrawDrag (*this, e)) added->finish();
    }
}

bool NotesCanvas::cancelDrag()
{
    if (! timeline.cancel()) return false;
    setMouseCursor (juce::MouseCursor::NormalCursor);
    return true;
}

/** Beside the pointer. Without words it says the hint again, if there is one about a note. */
void NotesCanvas::say (const juce::String& text, juce::Point<int> at)
{
    if (text.isNotEmpty()) return tip.show (text, at);
    if (! workspace.hints.shows (Hints::Topic::removeNote)) return tip.hide();
    const auto chosen = shown().selected();
    for (auto& n : notes())
        if (chosen.size() == 1 && chosen.front() == shown().keyOf (n)) return tip.show (Hints::textOf (Hints::Topic::removeNote), areaOf (n).getTopRight().toInt());
}

void NotesCanvas::hintChanged()
{
    repaint();
    say ({}, {});
}

/** Marks the note that was lit and the one that is now, and nothing else. */
void NotesCanvas::setHovered (std::optional<NoteKey> now)
{
    if (now == hovered) return;
    for (const auto& key : { std::exchange (hovered, now), now })
        if (key)
            for (auto& n : notes())
                if (n.start == key->start && n.pitch == key->pitch) repaintNote (n, 1);
}

juce::MouseCursor NotesCanvas::cursorFor (const Hit& hit) const
{
    using Cursor = juce::MouseCursor;
    if (state.tool == NoteTool::slice)          return hit ? Cursor::IBeamCursor : Cursor::CrosshairCursor;
    if (hit && hit.zone != Zone::body)          return Cursor::LeftRightResizeCursor;
    return hit || state.tool == NoteTool::pointer ? Cursor::NormalCursor : Cursor::CrosshairCursor;
}

void NotesCanvas::mouseMove (const juce::MouseEvent& e)
{
    if (timeline.current() != nullptr || shown().pattern() == 0) return;
    const auto hit = hitTest (e.position);
    setHovered (hit ? std::optional (shown().keyOf (*hit.note)) : std::nullopt);
    setMouseCursor (cursorFor (hit));

    Aim now;
    juce::String text;

    if (hit && state.tool == NoteTool::slice)
    {
        now.cut = *hit.note;
        now.at = edits::cutPlace (*hit.note, timeAt (e.position.x), grid (e.mods));
        text = "Cut at " + barText (shown().bars(), now.at);
    }
    else if (! hit && (state.tool == NoteTool::draw || state.tool == NoteTool::paint) && ! e.mods.isCommandDown())
    {
        const auto added = newNoteAt (e.position, e.mods);
        if (! added)            text = toJuce (added.error().message).substring (0, 1).toUpperCase() + toJuce (added.error().message).substring (1);
        else if (added->growth) text = added->growth->text;
        if (added) now.added = added->note;
        if (added && (state.tool == NoteTool::paint || e.mods.isShiftDown()) && grid (e.mods) > 0) now.added->length = std::min (now.added->length, grid (e.mods));
    }

    setAim (std::move (now));
    say (text, e.getPosition());
}

void NotesCanvas::mouseExit (const juce::MouseEvent&)
{
    if (timeline.current() != nullptr) return;
    setHovered ({});
    setAim ({});
    say ({}, {});
}

void NotesCanvas::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (wheel.isSmooth) scrolledAt = e.eventTime;
    const auto hit = e.mods.isAltDown() ? hitTest (e.position) : Hit {};
    if (! e.mods.isAltDown() && timeline.wheel (e, wheel)) return;
    if (timeline.current() != nullptr) return;

    // A notch of a wheel, or 12 points of a touchpad, is a pixel of the rows' height or four of a note's velocity.
    const float both = wheel.deltaY != 0.0f ? wheel.deltaY : wheel.deltaX;
    wheelRest += wheel.isSmooth ? both * 512.0 / 12.0 : both > 0.0f ? 1.0 : both < 0.0f ? -1.0 : 0.0;
    const int steps = (int) wheelRest, by = wheel.isReversed ? -steps : steps;
    wheelRest -= steps;
    if (by == 0) return;

    if (hit)
    {
        const std::vector<NoteKey> one { shown().keyOf (*hit.note) };
        auto parts = edits::take (notes(), shown().isSelected (*hit.note) ? shown().selected() : one);
        for (auto& n : parts.chosen) n.velocity = std::clamp (n.velocity + 4 * by, 1, 127);
        state.nextVelocity = std::clamp (hit.note->velocity + 4 * by, 1, 127);
        setNotes (workspace, shown().pattern(), "Note velocity", { { shown().track(), edits::join (std::move (parts)) } });
        if (onVelocityChanged) onVelocityChanged();
        return say ("Velocity " + juce::String (state.nextVelocity), e.getPosition());
    }

    const double at = (e.y + state.scrollY) / state.rows.height;
    state.rows.height = juce::jlimit (PitchRows::smallest, PitchRows::largest, state.rows.height + by);
    state.rows.isHeightChosen = true;
    state.scrollY = at * state.rows.height - e.y;
    repaint();
    if (timeline.onMoved) timeline.onMoved();
}

//==============================================================================
Hint NotesCanvas::hintAt (juce::Point<int> p, juce::ModifierKeys mods)
{
   #if JUCE_MAC
    const juce::String offGrid = "Cmd", select = "Cmd drag";
   #else
    const juce::String offGrid = "Alt", select = "Ctrl drag";
   #endif

    if (const auto* drag = timeline.current()) return { drag->describe(), { { offGrid, "Ignore grid" }, { "Esc", "Cancel" } } };
    if (shown().pattern() == 0) return {};
    const auto hit = hitTest (p.toFloat());
    const bool deletes = state.tool != NoteTool::pointer;

    if (! hit)
    {
        const auto place = pitchName (pitchAt ((float) p.y), state.key) + ", " + barText (shown().bars(), juce::jmax<Ticks> (0, timeAt ((float) p.x)));
        if (mods.isCommandDown() || state.tool == NoteTool::pointer)    return { place, { { "Drag", "Select" }, { "Double click", "Add note" }, { "Right click", "Menu" }, { "Middle drag", "Pan" } } };
        if (state.tool == NoteTool::slice)                              return { place, { { "Drag across notes", "Cut them" }, { "Right drag", "Delete" } } };
        if (state.tool == NoteTool::paint || mods.isShiftDown())        return { place, { { "Drag", "Add a note in each step" }, { "Right drag", "Delete" } } };
        return { place, { { "Click", "Add note" }, { "Drag", "Set length" }, { "Shift drag", "Paint" }, { select, "Select" }, { "Right drag", "Delete" } } };
    }

    const auto subject = pitchName (hit.note->pitch, state.key) + ", velocity " + juce::String (hit.note->velocity) + ", " + lengthText (shown().bars(), hit.note->length);
    if (state.tool == NoteTool::slice)  return { subject, { { "Click", "Cut" }, { "Drag down", "Cut several" }, { offGrid, "Ignore grid" } } };
    if (mods.isShiftDown())             return { subject, { { "Drag", "Copy" } } };
    if (ignoresGrid (mods))             return { subject, { { "Drag up or down", "Velocity" }, { "Drag sideways", "Ignore grid" } } };
    if (hit.zone != Zone::body)         return { subject, { { "Drag", "Length" }, { offGrid + " drag", "Ignore grid" } } };
    return { subject, { { "Drag", "Move" }, { "Drag edge", "Length" }, { offGrid + " drag", "Velocity" }, { "Shift drag", "Copy" }, { "Right click", deletes ? "Delete" : "Menu" }, { "Double click", "Values" } } };
}
}
