#include "NoteDrags.h"
#include "ui/notes/NoteChange.h"
#include "ui/support/TimeText.h"

/** The drags along a line: deleting, cutting and selecting. */
namespace daw::ui
{
namespace
{
/** A slanted eraser whose lower corner is where it deletes. */
juce::MouseCursor eraserCursor()
{
    static const juce::MouseCursor cursor = []
    {
        constexpr int side = 24, scale = 2;
        juce::Image image (juce::Image::ARGB, side * scale, side * scale, true);
        juce::Graphics g (image);
        g.addTransform (juce::AffineTransform::scale ((float) scale));

        juce::Path body, tip;
        body.addRoundedRectangle (4.0f, 8.0f, 17.0f, 9.0f, 2.0f);
        tip.addRoundedRectangle (4.0f, 8.0f, 6.5f, 9.0f, 2.0f);
        const auto turn = juce::AffineTransform::rotation (-0.7f, 4.0f, 17.0f).translated (0.0f, 4.0f);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.strokePath (body, juce::PathStrokeType (3.0f), turn);
        g.setColour (color::text);
        g.fillPath (body, turn);
        g.setColour (color::record);
        g.fillPath (tip, turn);
        return juce::MouseCursor (juce::ScaledImage (image, (double) scale), { 4, 20 });
    }();
    return cursor;
}

class EraseDrag final : public NoteChange
{
public:
    EraseDrag (NotesCanvas& c, const juce::MouseEvent& e) : NoteChange (c), last (c.placeAt (e.position)) { pass (e); }

    /** What could be seen at the press is what goes. A note that was under another stays, unless the way leads over a
        place where it was to be seen. */
    void pass (const juce::MouseEvent& e) override
    {
        const auto to = canvas.placeAt (e.position);
        const auto crossed = canvas.notesAlong (change ? before : canvas.notes(), last, to);
        last = to;
        if (crossed.empty()) return;

        if (! change)
        {
            begin ("Delete notes");
            notes = before = change->notesBefore (channel);
        }
        for (auto& n : crossed) count += (int) std::erase (notes, n);
    }

    void move (const juce::MouseEvent&) override
    {
        if (std::exchange (written, count) == count) return;
        set (notes);
        text = juce::String (count) + " deleted";
        workspace.hints.noteRemoved();
    }

    juce::MouseCursor cursor() const override   { return eraserCursor(); }

private:
    NotesCanvas::Place last;
    NoteList before, notes;
    int count = 0, written = 0;
};

//==============================================================================
class SliceDrag final : public NoteChange
{
public:
    SliceDrag (NotesCanvas& c, const juce::MouseEvent& e) : NoteChange (c), from (c.placeAt (e.position))
    {
        if (const auto hit = c.hitTest (e.position)) pressed = *hit.note;
    }

    ~SliceDrag() override                       { canvas.setCutLine ({}); }

    void move (const juce::MouseEvent& e) override
    {
        const auto to = canvas.placeAt (e.position);
        const bool isSlanted = isRealDrag (e) && std::abs (to.y - from.y) > (float) canvas.state.rows.height / 2.0f;
        const auto grid = canvas.grid (e.mods);
        if (! change) before = canvas.notes();
        auto notes = before;
        int count = 0;
        Ticks last = 0;
        const auto cut = [&] (const Note& n, Ticks at)
        {
            last = edits::cutPlace (n, at, grid);
            edits::cut (notes, canvas.shown().keyOf (n), last);
            ++count;
        };

        if (pressed) cut (*pressed, from.time);
        if (isSlanted)
            for (auto& n : canvas.notesAlong (before, from, to))
                if (n != pressed)
                {
                    const float middle = (float) canvas.state.rows.yOf (n.pitch) + (float) canvas.state.rows.height / 2.0f;
                    const double part = juce::jlimit (0.0, 1.0, (double) ((middle - from.y) / (to.y - from.y)));
                    cut (n, from.time + (Ticks) (part * (double) (to.time - from.time)));
                }

        canvas.setCutLine (isSlanted ? std::optional (std::pair (from, to)) : std::nullopt);
        text = count == 1 ? "Cut at " + barText (canvas.shown().bars(), last) : count > 1 ? juce::String (count) + " cut" : juce::String();
        if (count == 0 && ! change) return;
        begin ("Slice notes");
        set (std::move (notes), { {}, {}, motion::time::appear, true });
    }

    juce::MouseCursor cursor() const override   { return juce::MouseCursor::IBeamCursor; }
    Edges edges() const override                { return Edges::none; }

private:
    const NotesCanvas::Place from;
    NoteList before;
    std::optional<Note> pressed;
};

//==============================================================================
class MarqueeDrag final : public CanvasDrag
{
public:
    MarqueeDrag (NotesCanvas& c, const juce::MouseEvent& e) : canvas (c), from (c.placeAt (e.position))
    {
        if (e.mods.isCommandDown() || e.mods.isShiftDown()) kept = c.shown().selected();
    }

    ~MarqueeDrag() override                     { canvas.setMarquee ({}); }

    void move (const juce::MouseEvent& e) override
    {
        if (! isActive && ! isRealDrag (e)) return;
        isActive = true;
        const auto to = canvas.placeAt (e.position);
        const auto area = juce::Rectangle<float> ({ (float) canvas.state.axis.toX (from.time), from.y }, { (float) canvas.state.axis.toX (to.time), to.y }).toNearestInt();
        canvas.setMarquee (area.translated (0, -canvas.state.top()).withSize (juce::jmax (1, area.getWidth()), juce::jmax (1, area.getHeight())));

        auto found = canvas.notesIn (std::min (from.time, to.time), std::max (from.time, to.time), canvas.state.rows.pitchAt (area.getBottom()), canvas.state.rows.pitchAt (area.getY()));
        found.insert (found.end(), kept.begin(), kept.end());
        count = (int) found.size();
        canvas.workspace.selection.setNotes (std::move (found));
    }

    void finish() override                      { if (! isActive && kept.empty()) canvas.workspace.selection.setNotes ({}); }
    juce::String describe() const override      { return juce::String (count) + " selected"; }

private:
    NotesCanvas& canvas;
    const NotesCanvas::Place from;
    int count = 0;
    bool isActive = false;
    std::vector<NoteKey> kept;
};
}

//==============================================================================
std::unique_ptr<CanvasDrag> makeNoteEraseDrag (NotesCanvas& c, const juce::MouseEvent& e)      { return std::make_unique<EraseDrag> (c, e); }
std::unique_ptr<CanvasDrag> makeNoteSliceDrag (NotesCanvas& c, const juce::MouseEvent& e)      { return std::make_unique<SliceDrag> (c, e); }
std::unique_ptr<CanvasDrag> makeNoteMarqueeDrag (NotesCanvas& c, const juce::MouseEvent& e)    { return std::make_unique<MarqueeDrag> (c, e); }
}
