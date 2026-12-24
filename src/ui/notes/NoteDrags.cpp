#include "NoteDrags.h"
#include "ui/notes/NoteChange.h"
#include "ui/support/TimeText.h"

namespace daw::ui
{
namespace
{
/** Holds the notes that are selected, by one of them. As a click it selects only that one. */
class HoldDrag : public NoteChange
{
public:
    HoldDrag (NotesCanvas& c, const Note& n, const juce::MouseEvent& e) : NoteChange (c), grabbed (n), grabbedAt (c.timeAt (e.position.x))
    {
        hearNote (n.pitch, n.velocity);
        c.state.nextLength = n.length;
        c.state.nextVelocity = n.velocity;
    }

    void finish() override
    {
        if (! change && find() != nullptr) clicked();
        NoteChange::finish();
    }

protected:
    Note grabbed;
    edits::Parts parts;
    std::size_t place = 0;                      // of the grabbed one among the chosen
    Ticks length = 0;                           // of the pattern
    const Ticks grabbedAt;

    virtual void clicked()                      { workspace.selection.setNotes ({ canvas.shown().keyOf (grabbed) }); }

    /** With the notes as they are now, because others may have changed them since the press. False if the grabbed one
        is gone. */
    bool take (const char* label)
    {
        const auto* now = find();
        if (now == nullptr) return false;
        grabbed = *now;
        const auto key = canvas.shown().keyOf (grabbed);
        if (! workspace.selection.hasNote (key)) workspace.selection.setNotes ({ key });
        parts = edits::take (canvas.notes(), canvas.shown().selected());
        place = (std::size_t) (std::find (parts.chosen.begin(), parts.chosen.end(), grabbed) - parts.chosen.begin());
        length = canvas.shown().length();
        begin (label);
        follow (parts.chosen);
        return true;
    }

private:
    const Note* find() const
    {
        const auto& all = canvas.notes();
        const auto n = std::find_if (all.begin(), all.end(), [&] (auto& i) { return placeOf (i) == placeOf (grabbed); });
        return n != all.end() ? &*n : nullptr;
    }
};

class MoveDrag final : public HoldDrag
{
public:
    MoveDrag (NotesCanvas& c, const Note& n, const juce::MouseEvent& e, bool toggles)
        : HoldDrag (c, n, e), clickToggles (toggles), copiesAtPress (e.mods.isShiftDown()), beganOffGrid (ignoresGrid (e.mods)), grabbedY (c.toContent (e.position).y) {}

    ~MoveDrag() override                        { canvas.setOrigins ({}); }

    void move (const juce::MouseEvent& e) override
    {
        const auto distance = e.position - e.mouseDownPosition;
        if (! change && ! (isRealDrag (e) && start (std::abs (distance.y) > std::abs (distance.x)))) return;

        const bool isCopy = copiesAtPress || copiesNotes (e.mods);
        auto moved = parts.chosen, kept = parts.others;

        if (setsVelocity)
        {
            const int by = -juce::roundToInt (distance.y / 1.5f);
            for (auto& n : moved) n.velocity = std::clamp (n.velocity + by, 1, 127);
            canvas.state.nextVelocity = moved[place].velocity;
            text = "Velocity " + juce::String (canvas.state.nextVelocity);
        }
        else
        {
            // By whole grid steps, so that notes played slightly off the grid keep their feel.
            const float down = canvas.toContent (e.position).y - grabbedY;
            const bool isStraight = e.mods.isShiftDown() && ! copiesAtPress, isSideways = std::abs (distance.x) >= std::abs (distance.y);
            const auto grid = canvas.grid (e.mods);
            const auto wanted = isStraight && ! isSideways ? 0 : snap::nearest (canvas.timeAt (e.position.x) - grabbedAt, grid);
            const auto time = edits::move (moved, wanted, 0, length, grid);
            canvas.state.rows.raise (moved, isStraight && isSideways ? 0 : canvas.rowsAbove (down));
            text = nameOf (moved[place].pitch) + (time != 0 ? ", " + distanceText (workspace.scene, time) : juce::String());
            hearNote (moved[place].pitch, grabbed.velocity);
            if (isCopy) kept.insert (kept.end(), parts.chosen.begin(), parts.chosen.end());
        }

        canvas.setOrigins (setsVelocity || isCopy ? NoteList() : parts.chosen);
        workspace.selection.setNotes (canvas.shown().keysOf (moved));
        setMoved (std::move (moved), std::move (kept));
    }

    void finish() override
    {
        HoldDrag::finish();
        if (setsVelocity && canvas.onVelocityChanged) canvas.onVelocityChanged();
    }

    Edges edges() const override                { return setsVelocity ? Edges::none : Edges::both; }

private:
    const bool clickToggles, copiesAtPress, beganOffGrid;
    bool setsVelocity = false;
    const float grabbedY;

    void clicked() override
    {
        if (clickToggles)           workspace.selection.toggleNote (canvas.shown().keyOf (grabbed));
        else if (! copiesAtPress)   HoldDrag::clicked();
    }

    bool start (bool isVertical)
    {
        setsVelocity = beganOffGrid && isVertical;
        return take (setsVelocity ? "Note velocity" : copiesAtPress ? "Copy notes" : "Move notes");
    }
};

//==============================================================================
class ResizeDrag final : public HoldDrag
{
public:
    ResizeDrag (NotesCanvas& c, const Note& n, bool end, const juce::MouseEvent& e) : HoldDrag (c, n, e), isEnd (end) {}

    void move (const juce::MouseEvent& e) override
    {
        if (! change && ! (isRealDrag (e) && take (isEnd ? "Note length" : "Note start"))) return;

        const auto edge = isEnd ? grabbed.start + grabbed.length : grabbed.start;
        const auto by = snap::nearest (edge + canvas.timeAt (e.position.x) - grabbedAt, canvas.grid (e.mods)) - edge;
        const auto shortest = std::max<Ticks> (canvas.grid (e.mods), notation::ticksPerBeat / 16);

        auto changed = parts.chosen;
        edits::resize (changed, by, isEnd, shortest, length);
        canvas.state.nextLength = changed[place].length;
        text = nameOf (grabbed.pitch) + ", " + lengthText (canvas.shown().bars(), changed[place].length);
        workspace.selection.setNotes (canvas.shown().keysOf (changed));
        setMoved (std::move (changed), parts.others);
    }

    juce::MouseCursor cursor() const override   { return juce::MouseCursor::LeftRightResizeCursor; }
    Edges edges() const override                { return Edges::sideways; }

private:
    const bool isEnd;
};

//==============================================================================
class DrawDrag final : public NoteChange
{
public:
    DrawDrag (NotesCanvas& c, const NewNote& added, const juce::MouseEvent& e)
        : NoteChange (c), note (added.note), length (std::max (c.shown().length(), added.growth ? added.growth->length : 0)), pressedAt (c.timeAt (e.position.x)), pressedY (c.toContent (e.position).y)
    {
        begin ("Add note");
        if (added.growth) change->grow (*added.growth);
        others = change->notesBefore (channel);
        std::erase_if (others, [&] (auto& n) { return placeOf (n) == placeOf (note); });       // the copy of a note in a repeat is held itself
        write (note, true);
    }

    void move (const juce::MouseEvent& e) override
    {
        // A hand shakes by a few pixels while it clicks. After that the end of the note moves by as
        // much as the pointer does, instead of jumping to it.
        auto next = note;
        isResizing = isResizing || std::abs (e.getDistanceFromDragStartX()) >= 8;
        next.pitch = canvas.state.rows.above (note.pitch, canvas.rowsAbove (canvas.toContent (e.position).y - pressedY));

        if (isResizing)
        {
            const auto grid = canvas.grid (e.mods);
            const auto wanted = note.length + canvas.timeAt (e.position.x) - pressedAt;
            const auto shortest = std::min (std::max<Ticks> (grid, notation::ticksPerBeat / 16), length - note.start);
            next.length = std::clamp (snap::nearest (note.start + wanted, grid) - note.start, shortest, length - note.start);
            canvas.state.nextLength = next.length;
        }

        if (next != drawn) write (next, false);
    }

    Edges edges() const override                { return Edges::sideways; }

private:
    const Note note;
    Note drawn;
    const Ticks length, pressedAt;
    const float pressedY;
    NoteList others;
    bool isResizing = false;

    void write (const Note& n, bool isNew)
    {
        drawn = n;
        hear (n.pitch, n.velocity);
        workspace.selection.setNotes (canvas.shown().keysOf ({ n }));
        text = nameOf (n.pitch) + ", " + lengthText (canvas.shown().bars(), n.length);
        if (! isNew) return setMoved ({ n }, others);
        set (edits::join ({ { n }, others }));
        follow ({ n });
    }
};

//==============================================================================
class PaintDrag final : public NoteChange
{
public:
    PaintDrag (NotesCanvas& c, const NewNote& added, const juce::MouseEvent& e)
        : NoteChange (c), first (added.note), length (std::max (c.shown().length(), added.growth ? added.growth->length : 0)),
          step (c.grid (e.mods) > 0 ? c.grid (e.mods) : added.note.length), last (first.start)
    {
        begin ("Paint notes");
        if (added.growth) change->grow (*added.growth);
        notes = change->notesBefore (channel);
        pass (e);
    }

    /** Each step between the last place and this one, however far the pointer jumped. */
    void pass (const juce::MouseEvent& e) override
    {
        const auto placeOn = [&] (Ticks t) { return first.start + snap::down (t - first.start, step); };
        const auto to = placeOn (std::clamp<Ticks> (canvas.timeAt (e.position.x), 0, length - 1));
        for (auto at = std::min (last, to); at <= std::max (last, to); at += step) add (at);
        last = to;
    }

    void move (const juce::MouseEvent&) override
    {
        if (std::exchange (written, added.size()) == added.size()) return;
        workspace.selection.setNotes (canvas.shown().keysOf (added));
        text = juce::String (added.size()) + (added.size() == 1 ? " note" : " notes");
        set (notes);
    }

    Edges edges() const override                { return Edges::sideways; }

private:
    const Note first;
    const Ticks length, step;
    Ticks last;
    NoteList notes, added;
    std::size_t written = 0;

    void add (Ticks at)
    {
        if (at < 0 || at >= length || edits::isTaken (notes, first.pitch, at, step)) return;
        auto n = first;
        n.start = at;
        n.length = std::min (n.length, length - at);
        added.push_back (n);
        notes.insert (std::upper_bound (notes.begin(), notes.end(), n), n);
        hear (n.pitch, n.velocity);
    }
};

template <class Drag>
std::unique_ptr<CanvasDrag> makeAdding (NotesCanvas& c, const juce::MouseEvent& e)
{
    const auto added = c.newNoteAt (e.position, e.mods);
    if (added) return std::make_unique<Drag> (c, *added, e);
    c.workspace.report (added.error());
    return nullptr;
}
}

//==============================================================================
std::unique_ptr<CanvasDrag> makeNoteMoveDrag (NotesCanvas& c, const Note& n, const juce::MouseEvent& e, bool clickToggles)     { return std::make_unique<MoveDrag> (c, n, e, clickToggles); }
std::unique_ptr<CanvasDrag> makeNoteResizeDrag (NotesCanvas& c, const Note& n, bool isEnd, const juce::MouseEvent& e)          { return std::make_unique<ResizeDrag> (c, n, isEnd, e); }
std::unique_ptr<CanvasDrag> makeNoteDrawDrag (NotesCanvas& c, const juce::MouseEvent& e)                                       { return makeAdding<DrawDrag> (c, e); }
std::unique_ptr<CanvasDrag> makeNotePaintDrag (NotesCanvas& c, const juce::MouseEvent& e)                                      { return makeAdding<PaintDrag> (c, e); }
}
