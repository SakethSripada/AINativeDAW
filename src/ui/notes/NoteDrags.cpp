#include "NoteDrags.h"
#include "ui/support/NoteDrag.h"
#include "ui/support/Snap.h"
#include "ui/support/TimeText.h"

namespace daw::ui
{
namespace
{
class PitchDrag : public CanvasDrag
{
public:
    explicit PitchDrag (NotesCanvas& c) : canvas (c), workspace (c.workspace), channel (c.state.channel) {}
    ~PitchDrag() override                       { workspace.transport.endAudition(); }

    void finish() override                      { if (change) change->commit(); }
    juce::String describe() const override      { return text; }

protected:
    NotesCanvas& canvas;
    Workspace& workspace;
    const int channel;
    std::optional<NoteDrag> change;
    juce::String text;
    int heard = -1;

    void begin (const char* label)              { if (! change) change.emplace (workspace, workspace.selection.pattern(), label); }

    void set (NoteList notes)
    {
        if (const auto status = change->update ({ { channel, std::move (notes) } }); ! status) workspace.report (status.error());
    }

    void hear (int pitch, int velocity)
    {
        if (std::exchange (heard, pitch) != pitch) workspace.transport.audition (channel, pitch, velocity, Transport::Audition::held);
    }

    juce::String nameOf (int pitch) const       { return pitchName (pitch, canvas.state.key); }
};

//==============================================================================
class MoveDrag final : public PitchDrag
{
public:
    MoveDrag (NotesCanvas& c, const Note& n, const juce::MouseEvent& e)
        : PitchDrag (c), grabbed (n), parts (edits::take (c.notes(), c.selected())), length (c.pattern()->length),
          isCopy (e.mods.isShiftDown()), beganWithAlt (e.mods.isAltDown()), grabbedAt (c.timeAt (e.position.x)), grabbedY (c.toContent (e.position).y)
    {
        hear (n.pitch, n.velocity);
        c.state.nextLength = n.length;
        c.state.nextVelocity = n.velocity;
    }

    void move (const juce::MouseEvent& e) override
    {
        const auto distance = e.position - e.mouseDownPosition;
        if (! change && ! isRealDrag (e)) return;
        if (! change) setsVelocity = beganWithAlt && std::abs (distance.y) > std::abs (distance.x);
        begin (setsVelocity ? "Note velocity" : isCopy ? "Copy notes" : "Move notes");

        auto moved = parts.chosen;

        if (setsVelocity)
        {
            const int by = -juce::roundToInt (distance.y / 1.5f);
            for (auto& n : moved) n.velocity = std::clamp (n.velocity + by, 1, 127);
            canvas.state.nextVelocity = std::clamp (grabbed.velocity + by, 1, 127);
            text = "Velocity " + juce::String (canvas.state.nextVelocity);
        }
        else
        {
            // By whole grid steps, so that notes played slightly off the grid keep their feel.
            const auto time = snap::nearest (canvas.timeAt (e.position.x) - grabbedAt, canvas.grid (e.mods));
            const float down = canvas.toContent (e.position).y - grabbedY;
            const int rows = canvas.state.rows.above (grabbed.pitch, -juce::roundToInt (std::floor (down / (float) canvas.state.rows.height + 0.5f))) - grabbed.pitch;
            edits::move (moved, time, rows, length);
            text = nameOf (grabbed.pitch + rows) + (time != 0 ? ", " + distanceText (workspace.scene, time) : juce::String());
            hear (std::clamp (grabbed.pitch + rows, 0, 127), grabbed.velocity);
        }

        auto kept = parts.others;
        if (isCopy && ! setsVelocity) kept.insert (kept.end(), parts.chosen.begin(), parts.chosen.end());
        workspace.selection.setNotes (edits::keysOf (moved, canvas.patternNumber(), channel));
        set (edits::join ({ std::move (moved), std::move (kept) }));
    }

    Edges edges() const override                { return setsVelocity ? Edges::none : Edges::both; }

    ~MoveDrag() override
    {
        if (! isFinished && change) workspace.selection.setNotes (edits::keysOf (parts.chosen, canvas.patternNumber(), channel));
    }

    void finish() override
    {
        isFinished = true;
        PitchDrag::finish();
    }

private:
    Note grabbed;
    edits::Parts parts;
    Ticks length;
    bool isCopy, beganWithAlt, setsVelocity = false, isFinished = false;
    Ticks grabbedAt;
    float grabbedY;
};

//==============================================================================
class ResizeDrag final : public PitchDrag
{
public:
    ResizeDrag (NotesCanvas& c, const Note& n, bool end, const juce::MouseEvent& e)
        : PitchDrag (c), grabbed (n), parts (edits::take (c.notes(), c.selected())), length (c.pattern()->length), grabbedAt (c.timeAt (e.position.x)), isEnd (end)
    {
        c.state.nextLength = n.length;
    }

    void move (const juce::MouseEvent& e) override
    {
        if (! change && ! isRealDrag (e)) return;
        begin (isEnd ? "Note length" : "Note start");
        const auto edge = isEnd ? grabbed.start + grabbed.length : grabbed.start;
        const auto by = snap::nearest (edge + canvas.timeAt (e.position.x) - grabbedAt, canvas.grid (e.mods)) - edge;
        const auto shortest = std::max<Ticks> (canvas.grid (e.mods), notation::ticksPerBeat / 16);

        auto changed = parts.chosen;
        edits::resize (changed, by, isEnd, shortest, length);
        NoteList one { grabbed };
        edits::resize (one, by, isEnd, shortest, length);
        canvas.state.nextLength = one.front().length;
        text = nameOf (grabbed.pitch) + ", " + lengthText (workspace.scene.barsIn (workspace.selection.pattern()), one.front().length);
        workspace.selection.setNotes (edits::keysOf (changed, canvas.patternNumber(), channel));
        set (edits::join ({ std::move (changed), parts.others }));
    }

    juce::MouseCursor cursor() const override   { return juce::MouseCursor::LeftRightResizeCursor; }
    Edges edges() const override                { return Edges::sideways; }

private:
    Note grabbed;
    edits::Parts parts;
    Ticks length, grabbedAt;
    bool isEnd;
};

//==============================================================================
class DrawDrag final : public PitchDrag
{
public:
    DrawDrag (NotesCanvas& c, const juce::MouseEvent& e) : PitchDrag (c), length (c.pattern()->length)
    {
        const auto at = c.timeAt (e.position.x);
        isInside = at >= 0 && at < length;
        note.start = snap::down (at, c.grid (e.mods));
        note.pitch = c.pitchAt (e.position.y);
        note.length = std::min (c.state.nextLength, length - note.start);
        note.velocity = c.state.nextVelocity;
        pressedAt = at;
    }

    void move (const juce::MouseEvent& e) override
    {
        if (! isInside) return;
        const bool isFirst = ! change;
        begin ("Add note");
        auto next = note;

        // A hand shakes by a few pixels while it clicks. After that the end of the note moves by as
        // much as the pointer does, instead of jumping to it.
        isResizing = isResizing || std::abs (e.getDistanceFromDragStartX()) >= 8;
        if (isResizing)
        {
            const auto grid = canvas.grid (e.mods);
            const auto wanted = note.length + canvas.timeAt (e.position.x) - pressedAt;
            const auto shortest = std::min (std::max<Ticks> (grid, notation::ticksPerBeat / 16), length - note.start);
            next.length = std::clamp (snap::nearest (note.start + wanted, grid) - note.start, shortest, length - note.start);
            canvas.state.nextLength = next.length;
        }

        if (! isFirst && next == drawn) return;
        drawn = next;
        hear (drawn.pitch, drawn.velocity);
        auto notes = change->notesBefore (channel);
        notes.push_back (drawn);
        set (edits::tidy (std::move (notes)));
        workspace.selection.setNotes ({});
        text = nameOf (drawn.pitch) + ", " + lengthText (workspace.scene.barsIn (workspace.selection.pattern()), drawn.length);
    }

    Edges edges() const override                { return Edges::sideways; }

private:
    Note note, drawn;
    Ticks length, pressedAt = 0;
    bool isInside = false, isResizing = false;
};

//==============================================================================
class EraseDrag final : public PitchDrag
{
public:
    using PitchDrag::PitchDrag;

    void pass (const juce::MouseEvent& e) override      { move (e); }

    void move (const juce::MouseEvent& e) override
    {
        const auto hit = canvas.hitTest (e.position);
        if (! hit) return;
        begin ("Delete notes");
        std::vector<NoteKey> key { canvas.keyOf (*hit.note) };
        set (edits::take (canvas.notes(), key).others);
        text = juce::String (++count) + " deleted";
        workspace.hints.noteRemoved();
    }

private:
    int count = 0;
};

class SliceDrag final : public PitchDrag
{
public:
    SliceDrag (NotesCanvas& c, const Note& n) : PitchDrag (c), note (n) {}

    void move (const juce::MouseEvent& e) override
    {
        const auto cut = snap::nearest (canvas.timeAt (e.position.x), canvas.grid (e.mods));
        if (cut <= note.start || cut >= note.start + note.length) return;
        begin ("Slice note");
        std::vector<NoteKey> key { canvas.keyOf (note) };
        auto parts = edits::take (change->notesBefore (channel), key);
        if (parts.chosen.empty()) return;
        auto second = parts.chosen.front();
        parts.chosen.front().length = cut - note.start;
        second.start = cut;
        second.length = note.start + note.length - cut;
        parts.chosen.push_back (second);
        set (edits::join (std::move (parts)));
        text = "Cut at " + barText (workspace.scene.barsIn (workspace.selection.pattern()), cut);
    }

private:
    Note note;
};

class MuteDrag final : public PitchDrag
{
public:
    MuteDrag (NotesCanvas& c, bool m) : PitchDrag (c), mute (m) {}

    void pass (const juce::MouseEvent& e) override      { move (e); }

    void move (const juce::MouseEvent& e) override
    {
        const auto hit = canvas.hitTest (e.position);
        if (! hit || hit.note->mute == mute) return;
        begin (mute ? "Mute notes" : "Unmute notes");
        std::vector<NoteKey> key { canvas.keyOf (*hit.note) };
        auto parts = edits::take (canvas.notes(), key);
        for (auto& n : parts.chosen) n.mute = mute;
        set (edits::join (std::move (parts)));
    }

private:
    bool mute;
};

//==============================================================================
class MarqueeDrag final : public CanvasDrag
{
public:
    MarqueeDrag (NotesCanvas& c, const juce::MouseEvent& e, bool add)
        : canvas (c), startTime (c.timeAt (e.position.x)), startY (juce::roundToInt (c.toContent (e.position).y)), clickAdds (add), press (e)
    {
        if (e.mods.isCommandDown() || e.mods.isShiftDown()) kept = c.selected();
    }

    ~MarqueeDrag() override                     { canvas.setMarquee ({}); }

    void move (const juce::MouseEvent& e) override
    {
        if (! isActive && ! isRealDrag (e)) return;
        isActive = true;
        const auto end = juce::Point<int> (e.x, juce::roundToInt (canvas.toContent (e.position).y));
        const auto area = juce::Rectangle<int> (juce::Point<int> (juce::roundToInt (canvas.state.axis.toX (startTime)), startY), end);
        canvas.setMarquee (area.translated (0, -canvas.state.top()).withSize (juce::jmax (1, area.getWidth()), juce::jmax (1, area.getHeight())));

        auto found = canvas.notesIn (std::min (startTime, canvas.timeAt (e.position.x)), std::max (startTime, canvas.timeAt (e.position.x)),
                                     canvas.state.rows.pitchAt (area.getBottom()), canvas.state.rows.pitchAt (area.getY()));
        found.insert (found.end(), kept.begin(), kept.end());
        count = (int) found.size();
        canvas.workspace.selection.setNotes (std::move (found));
    }

    void finish() override
    {
        if (isActive || ! kept.empty()) return;
        if (! canvas.workspace.selection.notes().empty() || ! clickAdds) return canvas.workspace.selection.setNotes ({});
        const auto draw = makeNoteDrawDrag (canvas, press);
        draw->move (press);
        draw->finish();
    }

    juce::String describe() const override      { return juce::String (count) + " selected"; }

private:
    NotesCanvas& canvas;
    Ticks startTime;
    int startY, count = 0;
    bool clickAdds, isActive = false;
    juce::MouseEvent press;
    std::vector<NoteKey> kept;
};
}

//==============================================================================
std::unique_ptr<CanvasDrag> makeNoteMoveDrag (NotesCanvas& c, const Note& n, const juce::MouseEvent& e)     { return std::make_unique<MoveDrag> (c, n, e); }
std::unique_ptr<CanvasDrag> makeNoteResizeDrag (NotesCanvas& c, const Note& n, bool isEnd, const juce::MouseEvent& e)   { return std::make_unique<ResizeDrag> (c, n, isEnd, e); }
std::unique_ptr<CanvasDrag> makeNoteDrawDrag (NotesCanvas& c, const juce::MouseEvent& e)                    { return std::make_unique<DrawDrag> (c, e); }
std::unique_ptr<CanvasDrag> makeNoteEraseDrag (NotesCanvas& c)                                              { return std::make_unique<EraseDrag> (c); }
std::unique_ptr<CanvasDrag> makeNoteSliceDrag (NotesCanvas& c, const Note& n)                               { return std::make_unique<SliceDrag> (c, n); }
std::unique_ptr<CanvasDrag> makeNoteMuteDrag (NotesCanvas& c, bool mute)                                    { return std::make_unique<MuteDrag> (c, mute); }
std::unique_ptr<CanvasDrag> makeNoteMarqueeDrag (NotesCanvas& c, const juce::MouseEvent& e, bool add)       { return std::make_unique<MarqueeDrag> (c, e, add); }
}
