#include "ArrangementDrags.h"
#include "commands/ClipCommands.h"
#include "commands/PatternCommands.h"
#include "ui/support/Snap.h"
#include "ui/support/TimeText.h"
#include <set>

namespace daw::ui
{
namespace
{
/** What these drags have in common: the canvas, its project, and the open gesture. */
class ArrangementDrag : public CanvasDrag
{
public:
    explicit ArrangementDrag (ArrangementCanvas& c) : canvas (c), workspace (c.workspace) {}

    void finish() override                      { if (change) change->commit(); }
    juce::String describe() const override      { return text; }

protected:
    ArrangementCanvas& canvas;
    Workspace& workspace;
    std::optional<ProjectDrag> change;
    juce::String text;

    const Scene& scene() const                                  { return workspace.scene; }
    notation::Position positionOf (Ticks t) const               { return workspace.session.project().toPosition (t); }
    Ticks timeAt (const juce::MouseEvent& e) const              { return canvas.state.axis.toTicks (e.position.x); }
    void begin (const char* label)                              { if (! change) change.emplace (workspace, label); }

    ArrangementLayout::Hit hitAt (const juce::MouseEvent& e) const
    {
        return canvas.layout.hitTest (canvas.toContent (e.getPosition()), canvas.state.axis);
    }

    template <class Outcome>
    void check (const Outcome& outcome)                         { if (! outcome) workspace.report (outcome.error()); }
};

std::vector<ClipRef> refsOf (const std::vector<int>& numbers)
{
    std::vector<ClipRef> refs;
    for (int n : numbers) refs.push_back ({ n });
    return refs;
}

//==============================================================================
class MoveDrag final : public ArrangementDrag
{
public:
    MoveDrag (ArrangementCanvas& c, int clip, const juce::MouseEvent& e)
        : ArrangementDrag (c), clips (c.workspace.selection.clips()), isCopy (e.mods.isShiftDown()), grabbedAt (timeAt (e))
    {
        first = grabbedStart = scene().clip (clip)->start;
        for (int n : clips) if (const auto* item = scene().clip (n)) first = std::min (first, item->start);
        for (auto& item : scene().clipList()) before.insert (item.number);
    }

    void move (const juce::MouseEvent& e) override
    {
        if (! change && ! isRealDrag (e)) return;

        // The clip under the pointer lands on the grid and the others keep their distance to it.
        const auto target = canvas.snapped (grabbedStart + timeAt (e) - grabbedAt, e.mods);
        const auto distance = std::max (target - grabbedStart, -first);
        if (change && distance == lastDistance) return;
        begin (isCopy ? "Copy clips" : "Move clips");
        lastDistance = distance;

        const auto to = positionOf (first + distance);
        if (isCopy) check (change->update<commands::ClipCopy> ({ refsOf (clips), to }));
        else        check (change->update<commands::ClipMove> ({ refsOf (clips), to }));
        text = "Bar " + barText (scene(), grabbedStart + distance) + ", " + distanceText (scene(), distance);
    }

    void finish() override
    {
        ArrangementDrag::finish();
        if (! isCopy || ! change) return;

        std::vector<int> copies;
        for (auto& c : scene().clipList()) if (before.count (c.number) == 0) copies.push_back (c.number);
        workspace.selection.setClips (std::move (copies));
    }

private:
    std::vector<int> clips;
    std::set<int> before;
    bool isCopy;
    Ticks grabbedAt, grabbedStart = 0, first = 0, lastDistance = 0;
};

//==============================================================================
class TrimDrag final : public ArrangementDrag
{
public:
    TrimDrag (ArrangementCanvas& c, int n, bool end) : ArrangementDrag (c), number (n), isEnd (end), original (*scene().clip (n)) {}

    void move (const juce::MouseEvent& e) override
    {
        if (pressedAt < 0) pressedAt = timeAt (e);
        if (! change && ! isRealDrag (e)) return;
        const auto least = std::max<Ticks> (canvas.grid (e.mods), notation::ticksPerBeat / 8);
        const auto moved = canvas.snapped ((isEnd ? original.end() : original.start) + timeAt (e) - pressedAt, e.mods);
        const auto edge = isEnd ? std::max (moved, original.start + std::min (least, original.length)) : std::min (moved, original.end() - std::min (least, original.length));
        if (change && edge == lastEdge) return;
        begin (isEnd ? "Set clip end" : "Set clip start");
        lastEdge = edge;

        commands::ClipTrim::Args args { ClipRef { number }, {}, {} };
        (isEnd ? args.end : args.start) = positionOf (edge);
        check (change->update<commands::ClipTrim> (args));
        text = (isEnd ? "Ends at bar " : "Starts at bar ") + barText (scene(), edge) + ", "
                 + lengthText (scene(), isEnd ? edge - original.start : original.end() - edge);
    }

    juce::MouseCursor cursor() const override   { return juce::MouseCursor::LeftRightResizeCursor; }

private:
    int number;
    bool isEnd;
    ClipItem original;
    Ticks pressedAt = -1, lastEdge = -1;
};

//==============================================================================
class DrawDrag final : public ArrangementDrag
{
public:
    DrawDrag (ArrangementCanvas& c, int t, Ticks at, bool reusePattern) : ArrangementDrag (c), track (t), clicked (at)
    {
        const auto* current = scene().pattern (workspace.selection.pattern());
        if (reusePattern && current != nullptr && current->owner == track) pattern = current->number;
    }

    void move (const juce::MouseEvent& e) override
    {
        const auto grid = canvas.grid (e.mods), bar = scene().bar();

        if (! change)
        {
            start = snap::down (clicked, grid);
            begin ("Add clip");
        }

        // A click gives the usual length; dragging sets it.
        const auto usual = pattern != 0 ? scene().pattern (pattern)->length : std::max (grid, bar);
        auto length = usual;
        if (isRealDrag (e)) length = std::max (snap::up (timeAt (e) - start, grid), std::max<Ticks> (grid, notation::ticksPerBeat / 8));
        if (length == lastLength) return;
        lastLength = length;

        const auto added = pattern != 0 ? change->update<commands::ClipPlace> ({ PatternRef { pattern }, positionOf (start), commands::Beats { length } })
                                        : change->update<commands::ClipAdd> ({ TrackRef { track }, positionOf (start), commands::Beats { length }, {}, {} });
        check (added);
        clip = added ? added->number : 0;
        text = "Bar " + barText (scene(), start) + ", " + lengthText (scene(), length);
    }

    void finish() override
    {
        ArrangementDrag::finish();
        if (const auto* added = scene().clip (clip)) workspace.selection.selectClip (clip, track, added->pattern);
    }

private:
    int track, pattern = 0, clip = 0;
    Ticks clicked, start = 0, lastLength = -1;
};

//==============================================================================
class SliceDrag final : public ArrangementDrag
{
public:
    SliceDrag (ArrangementCanvas& c, int n) : ArrangementDrag (c), number (n) {}

    void move (const juce::MouseEvent& e) override
    {
        const auto cut = canvas.snapped (timeAt (e), e.mods);
        if (change && cut == lastCut) return;
        begin ("Slice clip");
        lastCut = cut;

        // On the edge of the clip there is nothing to cut, which isn't worth a message.
        (void) change->update<commands::ClipSplit> ({ ClipRef { number }, positionOf (cut) });
        text = "Cut at bar " + barText (scene(), cut);
    }

private:
    int number;
    Ticks lastCut = -1;
};

/** Mutes, or unmutes if it began on a muted clip, every clip that the pointer crosses. */
class MuteDrag final : public ArrangementDrag
{
public:
    MuteDrag (ArrangementCanvas& c, int n) : ArrangementDrag (c), value (scene().clip (n)->mute ? "off" : "on") {}

    void move (const juce::MouseEvent& e) override
    {
        const auto hit = hitAt (e);
        if (! hit || ! crossed.insert (hit.block->clip).second) return;
        begin (value == "on" ? "Mute clips" : "Unmute clips");
        values.push_back ({ { Kind::clip, hit.block->clip }, "mute", value });
        check (change->update (values));
        text = juce::String (values.size()) + (value == "on" ? " muted" : " unmuted");
    }

private:
    std::string value;
    std::set<int> crossed;
    std::vector<commands::Session::PropertyValue> values;
};

class EraseDrag final : public ArrangementDrag
{
public:
    using ArrangementDrag::ArrangementDrag;

    void move (const juce::MouseEvent& e) override
    {
        const auto hit = hitAt (e);
        if (! hit) return;
        begin ("Delete clips");
        clips.push_back ({ hit.block->clip });
        check (change->update<commands::ClipDelete> ({ clips }));
        text = juce::String (clips.size()) + " deleted";
    }

private:
    std::vector<ClipRef> clips;
};

//==============================================================================
class MarqueeDrag final : public ArrangementDrag
{
public:
    MarqueeDrag (ArrangementCanvas& c, const juce::MouseEvent& e)
        : ArrangementDrag (c), startTime (timeAt (e)), startY (c.toContent (e.getPosition()).y)
    {
        if (e.mods.isCommandDown() || e.mods.isShiftDown()) kept = workspace.selection.clips();
    }

    ~MarqueeDrag() override                     { canvas.setMarquee ({}); }

    void move (const juce::MouseEvent& e) override
    {
        if (! isActive && ! isRealDrag (e)) return;
        isActive = true;

        // Held as time, so that it stays on the same clips while the view scrolls below it.
        const auto end = canvas.toContent (e.getPosition());
        const auto area = juce::Rectangle<int> (juce::Point<int> (juce::roundToInt (canvas.state.axis.toX (startTime)), startY), end);
        canvas.setMarquee (area.withSize (juce::jmax (1, area.getWidth()), juce::jmax (1, area.getHeight())));

        auto clips = canvas.layout.clipsIn (area, canvas.state.axis);
        clips.insert (clips.end(), kept.begin(), kept.end());
        workspace.selection.setClips (std::move (clips));
        text = juce::String (workspace.selection.clips().size()) + " selected";
    }

    void finish() override                      { if (! isActive && kept.empty()) workspace.selection.clear(); }

private:
    Ticks startTime;
    int startY;
    bool isActive = false;
    std::vector<int> kept;
};

class PanDrag final : public CanvasDrag
{
public:
    explicit PanDrag (ArrangementCanvas& c) : canvas (c), origin (c.state.axis.origin), scrollY (c.state.scrollY) {}

    void move (const juce::MouseEvent& e) override
    {
        const auto moved = e.position - e.mouseDownPosition;
        canvas.state.axis.origin = juce::jmax (0.0, origin - moved.x * canvas.state.axis.ticksPerPixel);
        canvas.state.scrollY = scrollY - juce::roundToInt (moved.y);
        if (canvas.onViewMoved) canvas.onViewMoved();
    }

    juce::MouseCursor cursor() const override   { return juce::MouseCursor::DraggingHandCursor; }

private:
    ArrangementCanvas& canvas;
    double origin;
    int scrollY;
};
}

//==============================================================================
std::unique_ptr<CanvasDrag> makeMoveDrag (ArrangementCanvas& c, int clip, const juce::MouseEvent& e)    { return std::make_unique<MoveDrag> (c, clip, e); }
std::unique_ptr<CanvasDrag> makeTrimDrag (ArrangementCanvas& c, int clip, bool isEnd)                   { return std::make_unique<TrimDrag> (c, clip, isEnd); }
std::unique_ptr<CanvasDrag> makeDrawDrag (ArrangementCanvas& c, int track, Ticks at, bool reuse)        { return std::make_unique<DrawDrag> (c, track, at, reuse); }
std::unique_ptr<CanvasDrag> makeSliceDrag (ArrangementCanvas& c, int clip)                              { return std::make_unique<SliceDrag> (c, clip); }
std::unique_ptr<CanvasDrag> makeMuteDrag (ArrangementCanvas& c, int clip)                               { return std::make_unique<MuteDrag> (c, clip); }
std::unique_ptr<CanvasDrag> makeEraseDrag (ArrangementCanvas& c)                                        { return std::make_unique<EraseDrag> (c); }
std::unique_ptr<CanvasDrag> makeMarqueeDrag (ArrangementCanvas& c, const juce::MouseEvent& e)           { return std::make_unique<MarqueeDrag> (c, e); }
std::unique_ptr<CanvasDrag> makePanDrag (ArrangementCanvas& c)                                          { return std::make_unique<PanDrag> (c); }
}
