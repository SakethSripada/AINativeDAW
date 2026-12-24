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

/** What is held goes first, while everything that it gives back is still here. */
NotesCanvas::~NotesCanvas()
{
    timeline.cancel();
    workspace.hints.removeListener (this);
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
    if (const auto moved = timeline.movePicture())
    {
        if (playheadX >= 0) playheadX += moved->x;

        // The name of a note that begins before the view stays at the edge.
        if (moved->x != 0) repaint (0, 0, 48 + std::abs (moved->x), getHeight());
    }

    pointAgain();                                       // only now, when marks are counted from the new place
}

//==============================================================================
juce::Range<double> NotesCanvas::widthOf (const Note& n) const
{
    const double left = state.axis.toX (n.start);
    return { left, juce::jmax (left + 3.0, state.axis.toX (n.start + n.length)) };
}

NotesCanvas::Hit NotesCanvas::hitTest (juce::Point<float> p) const
{
    const auto time = timeAt (p.x);
    const int pitch = pitchAt (p.y);
    const auto& list = notes();

    // The last one is drawn on top.
    for (auto n = list.rbegin(); n != list.rend(); ++n)
    {
        if (n->pitch != pitch || time < n->start) continue;
        const auto width = widthOf (*n);
        if (p.x >= width.getEnd()) continue;
        const double edge = juce::jmin (8.0, width.getLength() / 3.0);
        return { &*n, p.x < width.getStart() + edge ? Zone::start : p.x >= width.getEnd() - edge ? Zone::end : Zone::body };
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
    if (from.y > to.y) std::swap (from, to);
    const double left = state.axis.toX (from.time), right = state.axis.toX (to.time), height = state.rows.height, down = to.y - from.y;
    const auto partAt = [&] (double y) { return down > 0.0 ? juce::jlimit (0.0, 1.0, (y - from.y) / down) : 0.0; };

    // Row by row: the notes that the way touches there, in the order they are drawn.
    struct Row { juce::Range<double> way; std::vector<const Note*> notes; };
    std::map<int, Row> rows;
    const int first = state.rows.rowOf (state.rows.pitchAt (juce::roundToInt (from.y))), last = state.rows.rowOf (state.rows.pitchAt (juce::roundToInt (to.y)));
    for (int row = first; row <= last; ++row)
        rows[row].way = juce::Range<double>::between (left + (right - left) * (row == first ? 0.0 : partAt (row * height)), left + (right - left) * (row == last ? 1.0 : partAt ((row + 1) * height)));

    for (auto& n : list)
        if (const auto row = rows.find (state.rows.rowOf (n.pitch)); row != rows.end())
            if (const auto width = widthOf (n); width.getStart() <= row->second.way.getEnd() && width.getEnd() > row->second.way.getStart()) row->second.notes.push_back (&n);

    // Which one is on top changes only where one begins or ends.
    std::set<const Note*> seen;
    for (auto& [number, row] : rows)
    {
        const auto look = [&] (double x)
        {
            if (x < row.way.getStart() || x > row.way.getEnd()) return;
            const auto top = std::find_if (row.notes.rbegin(), row.notes.rend(), [&] (auto* n) { return widthOf (*n).contains (x); });
            if (top != row.notes.rend()) seen.insert (*top);
        };

        look (row.way.getStart());
        for (auto* n : row.notes) { look (widthOf (*n).getStart()); look (widthOf (*n).getEnd()); }
    }

    NoteList found;
    for (auto& n : list) if (seen.contains (&n)) found.push_back (n);
    return found;
}

Result<NewNote> NotesCanvas::newNoteAt (juce::Point<float> p, juce::ModifierKeys mods) const
{
    const auto at = std::max<Ticks> (0, timeAt (p.x)), step = grid (mods);
    NewNote added;

    if (! shown().isPlayed (at))
    {
        auto growth = shown().growthTo (at);
        if (! growth) return growth.error();
        added.growth = std::move (*growth);
    }

    const auto length = added.growth ? added.growth->length : shown().length();
    const auto longer = length > shown().length() ? edits::repeated (notes(), shown().length(), length) : NoteList();
    const auto& all = longer.empty() ? notes() : longer;
    auto& n = added.note;
    n.start = snap::down (at, step);
    n.pitch = pitchAt (p.y);
    n.length = std::min (state.nextLength, length - n.start);
    n.velocity = state.nextVelocity;

    if (paints (mods))
    {
        if (step > 0) n.length = std::min (n.length, step);
        added.isTaken = edits::isTaken (all, n.pitch, n.start, step > 0 ? step : n.length);
        return added;
    }

    // Beside a shorter note that begins with the same step, the new one follows it instead of replacing it. On the
    // pale copy of a note in a repeat, the press takes hold of that one.
    const auto beginsHere = [&] { return std::find_if (all.begin(), all.end(), [&] (auto& i) { return placeOf (i) == placeOf (n); }); };
    auto other = beginsHere();
    for (; other != all.end() && other->start + other->length <= at; other = beginsHere()) n.start = other->start + other->length;
    if (other != all.end()) n = *other;
    n.length = std::min (n.length, length - n.start);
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
        return paints (e.mods) ? makeNotePaintDrag (*this, e) : makeNoteDrawDrag (*this, e);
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

    pointer.reset();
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
    pointer = Pointer { e.position, e.mods };
    pointAgain();
}

void NotesCanvas::pointAgain()
{
    if (! pointer || timeline.current() != nullptr || shown().pattern() == 0) return;
    const auto [position, mods] = *pointer;
    const auto hit = hitTest (position);
    setHovered (hit ? std::optional (shown().keyOf (*hit.note)) : std::nullopt);
    setMouseCursor (cursorFor (hit));

    Aim now;
    juce::String text;

    if (hit && state.tool == NoteTool::slice)
    {
        now.cut = *hit.note;
        now.at = edits::cutPlace (*hit.note, timeAt (position.x), grid (mods));
        text = "Cut at " + barText (shown().bars(), now.at);
    }
    else if (! hit && (state.tool == NoteTool::draw || state.tool == NoteTool::paint) && ! mods.isCommandDown())
    {
        const auto added = newNoteAt (position, mods);
        if (! added)            text = toJuce (added.error().message).substring (0, 1).toUpperCase() + toJuce (added.error().message).substring (1);
        else if (added->growth) text = added->growth->text;
        if (added && ! added->isTaken) now.added = added->note;
    }

    setAim (std::move (now));
    say (text, position.toInt());
}

void NotesCanvas::mouseExit (const juce::MouseEvent&)
{
    pointer.reset();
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
        if (paints (mods))                                              return { place, { { "Drag", "Add a note in each step" }, { "Right drag", "Delete" } } };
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
