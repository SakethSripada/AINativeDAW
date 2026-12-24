#include "LaneDrag.h"
#include "LaneDrags.h"
#include <algorithm>

/** Selecting points of a lane, and what is done to all that are selected. */
namespace daw::ui
{
bool isSame (const AutomationPoint& a, const AutomationPoint& b)
{
    return std::abs (a.at - b.at) <= 1 && std::abs (a.level - b.level) < 0.002f;
}

namespace
{
bool isAmong (const std::vector<AutomationPoint>& points, const AutomationPoint& p)
{
    return std::any_of (points.begin(), points.end(), [&] (auto& other) { return isSame (p, other); });
}
}

MovedPoints movePoints (const std::vector<AutomationPoint>& curve, const std::vector<AutomationPoint>& which, Ticks distance, float up)
{
    MovedPoints result;
    if (which.empty()) return { curve, {} };
    const Ticks first = which.front().at, last = which.back().at;
    distance = std::max (distance, -first);
    for (auto p : which) result.moved.push_back ({ p.at + distance, juce::jlimit (0.0f, 1.0f, p.level + up), p.bend });

    for (auto& p : curve)
    {
        const bool wasBetween = p.at >= first && p.at <= last, isPassedOver = p.at >= first + distance && p.at <= last + distance;
        if (! isAmong (which, p) && (wasBetween || ! isPassedOver || distance == 0)) result.curve.push_back (p);
    }

    result.curve.insert (result.curve.end(), result.moved.begin(), result.moved.end());
    std::stable_sort (result.curve.begin(), result.curve.end(), [] (auto& a, auto& b) { return a.at < b.at; });
    return result;
}

//==============================================================================
std::vector<AutomationPoint> LaneEditor::selectedOn (const AutomationKey& key) const
{
    std::vector<AutomationPoint> found;
    if (selected.empty() || ! (key == selectedKey)) return found;
    for (auto& p : pointsOf (key)) if (isAmong (selected, p)) found.push_back (p);
    return found;
}

void LaneEditor::select (const AutomationKey& key, std::vector<AutomationPoint> points)
{
    selectedKey = key;
    selected = std::move (points);
    canvas.repaintLanes();
    if (! selected.empty() && ! workspace.selection.clips().empty()) workspace.selection.setClips ({});         // a key like Delete can only mean one of them
}

bool LaneEditor::clearSelection()
{
    const bool hadAny = hasSelection();
    selected.clear();
    if (hadAny) canvas.repaintLanes();
    return hadAny;
}

void LaneEditor::deleteSelected()
{
    const auto which = selectedOn (selectedKey);
    auto points = pointsOf (selectedKey);
    std::erase_if (points, [&] (auto& p) { return isAmong (which, p); });
    if (const auto* lane = laneOf (selectedKey)) canvas.state.keepLane (lane->channel, selectedKey);        // also if these were all
    selected.clear();
    setCurve (workspace, selectedKey, std::move (points));
}

void LaneEditor::copySelected()
{
    const auto which = selectedOn (selectedKey);
    if (which.size() < 2) return workspace.report ({ "select at least two points to copy what is between them" });
    canvas.state.copiedCurve = ArrangementState::CopiedCurve { selectedKey, { which.front().at, which.back().at } };
}

void LaneEditor::moveSelected (Ticks distance, float up)
{
    auto moved = movePoints (pointsOf (selectedKey), selectedOn (selectedKey), distance, up);
    setCurve (workspace, selectedKey, std::move (moved.curve));
    select (selectedKey, std::move (moved.moved));
}

//==============================================================================
namespace
{
class PointsDrag final : public LaneDrag
{
public:
    PointsDrag (LaneEditor& e, const AutomationKey& k, const AutomationPoint& p, const juce::MouseEvent& event)
        : LaneDrag (e, k), which (e.selectedOn (k)), grabbed (p), grabbedAt (e.canvas.state.axis.toTicks (event.position.x)) {}

    ~PointsDrag() override                      { if (hasChanged() && ! isFinished) editor.select (key, which); }

    void move (const juce::MouseEvent& e) override
    {
        if (! hasChanged() && ! isRealDrag (e)) return describe (grabbed);

        // Straight up leaves the time alone, as with one point.
        hasMovedSideways = hasMovedSideways || std::abs (e.getDistanceFromDragStartX()) >= 3;
        const Ticks target = grabbed.at + editor.canvas.state.axis.toTicks (e.position.x) - grabbedAt;
        const Ticks distance = hasMovedSideways ? editor.canvas.snapped (target, e.mods) - grabbed.at : 0;
        const auto now = movePoints (before, which, distance, climb (e));
        show (now.curve);
        editor.select (key, now.moved);
        if (const auto held = std::find (which.begin(), which.end(), grabbed); held != which.end()) describe (now.moved[(std::size_t) (held - which.begin())]);
    }

    /** A click without a drag chooses the one that was clicked. */
    void finish() override
    {
        isFinished = true;
        if (! hasChanged()) return editor.select (key, { grabbed });
        LaneDrag::finish();
    }

private:
    const std::vector<AutomationPoint> which;
    const AutomationPoint grabbed;
    const Ticks grabbedAt;
    bool hasMovedSideways = false, isFinished = false;
};

class PointMarquee final : public LaneDrag
{
public:
    PointMarquee (LaneEditor& e, const AutomationKey& k, const juce::MouseEvent& event)
        : LaneDrag (e, k), startTime (e.canvas.state.axis.toTicks (event.position.x)), startY (e.canvas.toContent (event.getPosition()).y)
    {
        if (event.mods.isCommandDown() || event.mods.isShiftDown()) kept = e.selectedOn (k);
    }

    ~PointMarquee() override                    { editor.canvas.setMarquee ({}); }

    void move (const juce::MouseEvent& e) override
    {
        const auto* lane = editor.laneOf (key);
        if (lane == nullptr || (! isActive && ! isRealDrag (e))) return;
        isActive = true;

        // Held as time, so that it stays on the same points while the view scrolls below it.
        const auto& axis = editor.canvas.state.axis;
        const auto end = editor.canvas.toContent (e.getPosition());
        auto area = juce::Rectangle<int> (juce::Point<int> (juce::roundToInt (axis.toX (startTime)), startY), end);
        area = area.withSize (juce::jmax (1, area.getWidth()), juce::jmax (1, area.getHeight()));
        editor.canvas.setMarquee (area);

        constexpr int reach = 3;            // a point is more than its middle
        const auto touched = area.expanded (reach).translated (0, -editor.canvas.state.top());
        auto points = kept;
        for (auto& p : before)
            if (touched.contains (juce::roundToInt (axis.toX (p.at)), juce::roundToInt (editor.yOf (*lane, p.level))) && ! isAmong (kept, p)) points.push_back (p);
        std::sort (points.begin(), points.end(), [] (auto& a, auto& b) { return a.at < b.at; });
        text = juce::String (points.size()) + (points.size() == 1 ? " point" : " points");
        editor.select (key, std::move (points));
    }

    void finish() override                      { if (! isActive && kept.empty()) editor.clearSelection(); }

private:
    const Ticks startTime;
    const int startY;
    bool isActive = false;
    std::vector<AutomationPoint> kept;
};
}

std::unique_ptr<CanvasDrag> makePointsDrag (LaneEditor& e, const AutomationKey& k, const AutomationPoint& p, const juce::MouseEvent& event)     { return std::make_unique<PointsDrag> (e, k, p, event); }
std::unique_ptr<CanvasDrag> makePointMarquee (LaneEditor& e, const AutomationKey& k, const juce::MouseEvent& event)                             { return std::make_unique<PointMarquee> (e, k, event); }
}
