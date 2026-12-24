#include "LaneDrags.h"
#include "ui/arrangement/ArrangementCanvas.h"
#include "ui/controls/ValueControl.h"
#include "ui/support/Snap.h"
#include "ui/support/TimeText.h"

namespace daw::ui
{
namespace
{
/** The pointer's height for which a drag covers the whole range of a value. */
constexpr float wholeRange = 30.0f;

class LaneDrag : public CanvasDrag
{
public:
    LaneDrag (const LaneEditor& e, AutomationKey k) : editor (e), key (std::move (k))
    {
        if (const auto* item = editor.workspace.scene.curve (key)) before = item->points;
    }

    void finish() override                      { if (change) change->commit(); }
    juce::String describe() const override      { return text; }

    Edges edges() const override                { return Edges::sideways; }

protected:
    const LaneEditor& editor;
    const AutomationKey key;
    std::vector<AutomationPoint> before;
    juce::String text;

    void show (const std::vector<AutomationPoint>& points)
    {
        if (! change) change.emplace (editor.workspace, "Automation");
        if (const auto done = change->update<commands::AutomationDraw> ({ { key.ref, key.property }, points }); ! done) editor.workspace.report (done.error());
    }

    bool hasChanged() const                     { return change.has_value(); }
    void describe (const AutomationPoint& p)    { text = "Bar " + barText (editor.workspace.scene, p.at) + ", " + editor.textFor (key, p.level); }

    /** How far the pointer has gone up since the press, as part of the range. */
    float climb (const juce::MouseEvent& e)     { return (float) (fine.move ((e.mouseDownPosition.y - e.position.y) / wholeRange * scale, e.mods.isShiftDown()) - 0.5) / (float) scale; }

private:
    static constexpr double scale = 0.25;       // FineDrag stays within 0 to 1, and a drag can go both ways
    std::optional<ProjectDrag> change;
    FineDrag fine = [] { FineDrag f; f.begin (0.5); return f; }();
};

//==============================================================================
class PointDrag final : public LaneDrag
{
public:
    PointDrag (const LaneEditor& e, const AutomationKey& k, int i, const juce::MouseEvent& event)
        : LaneDrag (e, k), index ((std::size_t) i), grabbedAt (editor.canvas.state.axis.toTicks (event.position.x)) {}

    void move (const juce::MouseEvent& e) override
    {
        if (index >= before.size()) return;
        if (! hasChanged() && ! isRealDrag (e)) return describe (before[index]);

        auto points = before;
        auto& p = points[index];
        const auto distance = editor.canvas.state.axis.toTicks (e.position.x) - grabbedAt;

        // A drag straight up leaves the time alone, also of a point that isn't on the grid.
        if (hasMovedSideways = hasMovedSideways || std::abs (e.getDistanceFromDragStartX()) >= 3; hasMovedSideways)
            p.at = std::clamp (editor.canvas.snapped (p.at + distance, e.mods), index > 0 ? points[index - 1].at : 0,
                               index + 1 < points.size() ? points[index + 1].at : std::numeric_limits<Ticks>::max());

        p.level = juce::jlimit (0.0f, 1.0f, p.level + climb (e));
        show (points);
        describe (p);
    }

private:
    const std::size_t index;
    const Ticks grabbedAt;
    bool hasMovedSideways = false;
};

//==============================================================================
class LineDrag final : public LaneDrag
{
public:
    LineDrag (const LaneEditor& e, const AutomationKey& k, int i) : LaneDrag (e, k), left (i) {}

    void move (const juce::MouseEvent& e) override
    {
        if (before.empty() || (! hasChanged() && ! isRealDrag (e))) return;
        auto points = before;
        const float up = climb (e);
        const int right = left + 1;
        const bool hasLeft = left >= 0, hasRight = right < (int) points.size();

        if (hasLeft && hasRight && points[(std::size_t) left].bend < 1.0f && std::abs (points[(std::size_t) left].level - points[(std::size_t) right].level) > 0.001f)
        {
            // Upwards is upwards, whichever way the line goes.
            auto& p = points[(std::size_t) left];
            const bool isRising = points[(std::size_t) right].level > p.level;
            p.bend = juce::jlimit (-0.98f, 0.98f, p.bend + (isRising ? -up : up) * 1.6f);
            if (std::abs (p.bend) < 0.04f) p.bend = 0.0f;
            text = "Bend " + juce::String (juce::roundToInt (p.bend * 100.0f)) + " %";
        }
        else
        {
            const bool isHeld = hasLeft && points[(std::size_t) left].bend >= 1.0f;
            auto& shown = points[(std::size_t) (hasLeft ? left : right)];
            if (hasLeft && hasRight && ! isHeld) points[(std::size_t) right].level = juce::jlimit (0.0f, 1.0f, points[(std::size_t) right].level + up);
            shown.level = juce::jlimit (0.0f, 1.0f, shown.level + up);
            text = editor.textFor (key, shown.level);
        }

        show (points);
    }

    juce::MouseCursor cursor() const override       { return juce::MouseCursor::UpDownResizeCursor; }
    Edges edges() const override                    { return Edges::none; }

private:
    const int left;
};

//==============================================================================
class FreehandDrag final : public LaneDrag
{
public:
    FreehandDrag (const LaneEditor& e, const AutomationKey& k, const juce::MouseEvent& event) : LaneDrag (e, k)
    {
        const auto* lane = editor.laneOf (key);
        last = { editor.canvas.state.axis.toTicks (event.position.x), lane != nullptr ? editor.levelAt (*lane, event.position.y) : 0.0f };
    }

    void pass (const juce::MouseEvent& e) override
    {
        const auto* lane = editor.laneOf (key);
        if (lane == nullptr) return;
        const auto& axis = editor.canvas.state.axis;
        const AutomationPoint now { std::max<Ticks> (0, axis.toTicks (e.position.x)), editor.levelAt (*lane, e.position.y) };
        const auto step = e.mods.isAltDown() ? std::max<Ticks> (1, axis.toTicks (3.0) - axis.toTicks (0.0))
                                             : visibleGrid (notation::ticksPerBeat / 4, axis, editor.workspace.scene.bar(), 4.0);

        // Every step on the way, because a fast pointer skips pixels.
        const auto from = std::min (last.at, now.at), to = std::max (last.at, now.at);
        for (auto t = snap::nearest (from, step); t <= std::max (to, snap::nearest (from, step)); t += step)
        {
            const double way = now.at == last.at ? 1.0 : juce::jlimit (0.0, 1.0, (double) (t - last.at) / (double) (now.at - last.at));
            drawn[t] = last.level + (float) way * (now.level - last.level);
        }

        last = now;
    }

    void move (const juce::MouseEvent& e) override
    {
        pass (e);
        if (drawn.empty()) return;
        std::vector<AutomationPoint> points;
        const auto start = drawn.begin()->first, end = drawn.rbegin()->first;
        for (auto& p : before) if (p.at < start) points.push_back (p);
        for (auto& [at, level] : drawn) points.push_back ({ at, level, 0.0f });
        for (auto& p : before) if (p.at > end) points.push_back (p);
        show (points);
        describe (last);
    }

    juce::MouseCursor cursor() const override       { return juce::MouseCursor::CrosshairCursor; }

private:
    AutomationPoint last;
    std::map<Ticks, float> drawn;
};

//==============================================================================
class PointEraseDrag final : public LaneDrag
{
public:
    PointEraseDrag (const LaneEditor& e, const AutomationKey& k) : LaneDrag (e, k), left (before) { text = "Delete points"; }

    void pass (const juce::MouseEvent& e) override  { move (e); }

    void move (const juce::MouseEvent& e) override
    {
        const auto hit = editor.hitTest (e.getPosition());
        if (hit.part != LaneEditor::Hit::Part::point || ! (hit.key == key) || hit.index >= (int) left.size()) return;
        left.erase (left.begin() + hit.index);
        show (left);
    }

private:
    std::vector<AutomationPoint> left;
};
}

std::unique_ptr<CanvasDrag> makePointDrag (const LaneEditor& e, const AutomationKey& k, int index, const juce::MouseEvent& event)   { return std::make_unique<PointDrag> (e, k, index, event); }
std::unique_ptr<CanvasDrag> makeLineDrag (const LaneEditor& e, const AutomationKey& k, int index)                                  { return std::make_unique<LineDrag> (e, k, index); }
std::unique_ptr<CanvasDrag> makeFreehandDrag (const LaneEditor& e, const AutomationKey& k, const juce::MouseEvent& event)          { return std::make_unique<FreehandDrag> (e, k, event); }
std::unique_ptr<CanvasDrag> makePointEraseDrag (const LaneEditor& e, const AutomationKey& k)                                       { return std::make_unique<PointEraseDrag> (e, k); }
}
