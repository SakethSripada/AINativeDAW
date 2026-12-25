#include "LaneEditor.h"
#include "ui/arrangement/ArrangementCanvas.h"
#include "ui/arrangement/LaneDrags.h"
#include "ui/support/PointerMenu.h"
#include "ui/support/Prompt.h"
#include "ui/support/TimeText.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
using Part = LaneEditor::Hit::Part;

namespace
{
constexpr float margin = 6.0f, pointReach = 7.0f, lineReach = 6.0f;
}

LaneEditor::LaneEditor (ArrangementCanvas& c, const LaneValues& v) : canvas (c), workspace (c.workspace), values (v) {}

const LaneEditor::Lane* LaneEditor::laneOf (const AutomationKey& key) const
{
    const auto& lanes = canvas.layout.lanes();
    const auto found = std::find_if (lanes.begin(), lanes.end(), [&] (auto& l) { return l.key == key; });
    return found != lanes.end() ? &*found : nullptr;
}

const std::vector<AutomationPoint>& LaneEditor::pointsOf (const AutomationKey& key) const
{
    static const std::vector<AutomationPoint> none;
    const auto* item = workspace.scene.curve (key);
    return item != nullptr ? item->points : none;
}

juce::String LaneEditor::textFor (const AutomationKey& key, float level) const
{
    const auto* value = values.find (key);
    return value != nullptr ? value->textFor (level) : juce::String();
}

float LaneEditor::xOf (Ticks t) const       { return (float) canvas.state.axis.toX (t); }

float LaneEditor::yOf (const Lane& lane, float level) const
{
    const auto bottom = (float) (lane.bottom() - canvas.state.top()) - margin - 1.0f;
    return bottom - level * ((float) ArrangementState::laneHeight - 2.0f * margin - 1.0f);
}

float LaneEditor::levelAt (const Lane& lane, float y) const
{
    return juce::jlimit (0.0f, 1.0f, (yOf (lane, 0.0f) - y) / (yOf (lane, 0.0f) - yOf (lane, 1.0f)));
}

//==============================================================================
void LaneEditor::paint (juce::Graphics& g, juce::Rectangle<int> visible) const
{
    for (auto& lane : canvas.layout.lanes())
        if (lane.bottom() - canvas.state.top() > visible.getY() && lane.y - canvas.state.top() < visible.getBottom())
            paintLane (g, lane, visible);
}

void LaneEditor::paintLane (juce::Graphics& g, const Lane& lane, juce::Rectangle<int> visible) const
{
    const juce::Rectangle<int> area (visible.getX(), lane.y - canvas.state.top(), visible.getWidth(), ArrangementState::laneHeight);
    const auto* track = workspace.scene.track (lane.channel);
    const auto tint = track != nullptr ? track->color : color::on;
    const auto& points = pointsOf (lane.key);

    g.setColour (juce::Colours::black.withAlpha (0.16f));       // darker than the tracks, and the grid stays visible
    g.fillRect (area);
    g.setColour (color::lineRow);
    g.fillRect (area.withTop (area.getBottom() - 1));

    if (points.empty())
    {
        const auto* value = values.find (lane.key);
        if (value == nullptr) return;
        const float y = std::round (yOf (lane, value->level())) + 0.5f;
        const float dashes[] { 4.0f, 4.0f };
        g.setColour (tint.withAlpha (0.6f));
        g.drawDashedLine ({ (float) visible.getX() - (float) (visible.getX() % 8), y, (float) visible.getRight(), y }, dashes, 2, 1.0f);
        return;
    }

    const float left = (float) visible.getX() - 2.0f, right = (float) visible.getRight() + 2.0f;
    juce::Path line;

    // Starts from the last point before the visible part, so long curves cost no more than short ones.
    const auto after = std::upper_bound (points.begin(), points.end(), canvas.state.axis.toTicks (left), [] (Ticks t, auto& p) { return t < p.at; });
    auto from = after == points.begin() ? after : std::prev (after);
    line.startNewSubPath (left, yOf (lane, from->level));
    line.lineTo (std::max (left, xOf (from->at)), yOf (lane, from == points.begin() || xOf (from->at) >= left ? from->level : ui::levelAt (points, canvas.state.axis.toTicks (left))));

    for (auto to = std::next (from); to != points.end() && xOf (from->at) < right; from = to++)
    {
        const float x1 = xOf (from->at), x2 = xOf (to->at);

        if (from->bend >= 1.0f)
            line.lineTo (x2, yOf (lane, from->level));
        else if (from->bend != 0.0f && x2 > x1)
            for (float x = std::max (x1, left); x < std::min (x2, right); x += 2.0f)
                line.lineTo (x, yOf (lane, levelBetween (*from, *to, (double) (x - x1) / (double) (x2 - x1))));

        line.lineTo (x2, yOf (lane, to->level));
    }

    line.lineTo (std::max (right, line.getCurrentPosition().x), line.getCurrentPosition().y);

    const bool isOnLine = hovered.key == lane.key && hovered.part == Part::line;
    drawCurve (g, line, isOnLine ? tint.interpolatedWith (juce::Colours::white, 0.4f) : tint, yOf (lane, 1.0f), yOf (lane, 0.0f));

    // A freehand curve is a line of points; they would hide it.
    const auto first = std::lower_bound (points.begin(), points.end(), canvas.state.axis.toTicks (left), [] (auto& p, Ticks t) { return p.at < t; });
    const auto chosen = selectedOn (lane.key);
    float lastX = -100.0f;

    for (auto p = first; p != points.end() && xOf (p->at) < right; ++p)
    {
        const bool isHovered = hovered == Hit { lane.key, Part::point, (int) (p - points.begin()) };
        const float x = xOf (p->at), y = yOf (lane, p->level);
        const bool isSelected = std::any_of (chosen.begin(), chosen.end(), [&] (auto& c) { return isSame (c, *p); });
        const bool isCrowded = x - lastX < 6.0f && std::abs (y - yOf (lane, (p != points.begin() ? std::prev (p) : p)->level)) < 6.0f;
        if (isCrowded && ! isHovered && ! isSelected) continue;
        lastX = x;
        drawHandle (g, { x, y }, isHovered || isSelected ? color::select : tint, isHovered ? 9.0f : isSelected ? 8.0f : 6.0f);
    }

    if (hovered.key == lane.key && hovered.part == Part::point && hovered.index < (int) points.size()) paintValue (g, lane, points[(std::size_t) hovered.index]);
}

/** The value beside the point that the pointer is on. */
void LaneEditor::paintValue (juce::Graphics& g, const Lane& lane, const AutomationPoint& p) const
{
    const auto text = textFor (lane.key, p.level);
    const int width = juce::roundToInt (textWidth (text, TextStyle::small)) + 10, x = juce::roundToInt (xOf (p.at));
    const int y = juce::jlimit (lane.y - canvas.state.top() + 2, lane.bottom() - canvas.state.top() - 18, juce::roundToInt (yOf (lane, p.level)) - 8);
    const auto area = juce::Rectangle<int> (x + 9 + width <= canvas.getWidth() ? x + 9 : x - 9 - width, y, width, 16);
    drawFloating (g, area.toFloat(), color::menu, size::radiusItem);
    g.setColour (color::text);
    drawText (g, text, TextStyle::small, area, juce::Justification::centred);
}

//==============================================================================
LaneEditor::Hit LaneEditor::hitTest (juce::Point<int> p) const
{
    const auto* lane = canvas.layout.laneAt (canvas.toContent (p).y);
    if (lane == nullptr) return {};
    const auto& points = pointsOf (lane->key);
    const auto at = p.toFloat();
    Hit hit { lane->key, Part::empty, -1 };
    float nearest = pointReach;

    for (auto i = std::lower_bound (points.begin(), points.end(), canvas.state.axis.toTicks (at.x - pointReach), [] (auto& point, Ticks t) { return point.at < t; });
         i != points.end() && xOf (i->at) <= at.x + pointReach; ++i)
        if (const float distance = at.getDistanceFrom ({ xOf (i->at), yOf (*lane, i->level) }); distance <= nearest)
        {
            nearest = distance;
            hit = { lane->key, Part::point, (int) (i - points.begin()) };
        }

    if (hit.part == Part::point || points.empty()) return hit;

    const auto t = canvas.state.axis.toTicks (at.x);
    hit.index = (int) (std::upper_bound (points.begin(), points.end(), t, [] (Ticks value, auto& point) { return value < point.at; }) - points.begin()) - 1;
    if (std::abs (yOf (*lane, ui::levelAt (points, t)) - at.y) <= lineReach) hit.part = Part::line;
    return hit;
}

std::unique_ptr<CanvasDrag> LaneEditor::beginDrag (const juce::MouseEvent& e)
{
    const auto hit = hitTest (e.getPosition());
    if (const auto* lane = laneOf (hit.key))
    {
        // It stays when its last point goes.
        canvas.state.keepLane (lane->channel, hit.key);
        workspace.selectTrack (lane->channel);
    }

    if (e.mods.isPopupMenu())
    {
        if (hit.part == Part::point || workspace.tool() == Tool::draw) return makePointEraseDrag (*this, hit.key);
        showLineMenu (hit.key, hit.index, std::max<Ticks> (0, canvas.state.axis.toTicks (e.position.x)));
        return nullptr;
    }

    if (workspace.tool() == Tool::draw && hit.part != Part::point) return makeFreehandDrag (*this, hit.key, e);
    if (hit.part == Part::point)
    {
        const auto point = pointsOf (hit.key)[(std::size_t) hit.index];
        auto chosen = selectedOn (hit.key);
        const auto place = std::find (chosen.begin(), chosen.end(), point);

        if (e.mods.isCommandDown())
        {
            if (place != chosen.end()) chosen.erase (place); else chosen.insert (std::upper_bound (chosen.begin(), chosen.end(), point, [] (auto& a, auto& b) { return a.at < b.at; }), point);
            select (hit.key, std::move (chosen));
            return nullptr;
        }

        if (place != chosen.end() && chosen.size() > 1) return makePointsDrag (*this, hit.key, point, e);
        clearSelection();
        return makePointDrag (*this, hit.key, hit.index, e);
    }

    if (hit.part == Part::line && ! e.mods.isCommandDown()) return makeLineDrag (*this, hit.key, hit.index);
    return hit ? makePointMarquee (*this, hit.key, e) : nullptr;
}

void LaneEditor::doubleClick (const juce::MouseEvent& e)
{
    const auto hit = hitTest (e.getPosition());
    const auto* lane = laneOf (hit.key);
    if (lane == nullptr) return;
    if (hit.part == Part::point) return askForValue (hit.key, hit.index);

    auto points = pointsOf (hit.key);
    AutomationPoint added { canvas.snapped (canvas.state.axis.toTicks (e.position.x), e.mods), levelAt (*lane, e.position.y), 0.0f };
    if (hit.part == Part::line) added.level = ui::levelAt (points, added.at);
    points.insert (std::upper_bound (points.begin(), points.end(), added.at, [] (Ticks t, auto& p) { return t < p.at; }), added);
    setCurve (workspace, hit.key, std::move (points));
}

void LaneEditor::askForValue (const AutomationKey& key, int index)
{
    const auto& points = pointsOf (key);
    if (index >= (int) points.size()) return;

    askForText (canvas, values.nameOf (key), textFor (key, points[(std::size_t) index].level), [this, key, point = points[(std::size_t) index]] (juce::String text)
    {
        // The curve may have changed while the box was open.
        auto now = pointsOf (key);
        const auto place = std::find (now.begin(), now.end(), point);
        const auto* value = values.find (key);
        if (place == now.end() || value == nullptr) return;
        const auto level = value->levelFor (text);
        if (! level) return workspace.report (level.error());
        place->level = *level;
        setCurve (workspace, key, std::move (now));
    });
}

/** What the menu copies: what the selected points are around, or the range that is selected, or else the section, or else the four bars around a place. */
TimeRange LaneEditor::stretchAt (const AutomationKey& key, Ticks t) const
{
    if (const auto chosen = selectedOn (key); chosen.size() > 1 && chosen.front().at <= t && t <= chosen.back().at) return { chosen.front().at, chosen.back().at };
    if (const auto range = workspace.selection.range(); range && range->start <= t && t < range->end) return *range;
    const auto& bars = workspace.scene.bars();
    for (auto& s : workspace.scene.sectionList()) if (s.start <= t && t < s.end) return { s.start, s.end };
    const int bar = (bars.barAt (t) - 1) / 4 * 4 + 1;
    return { bars.startOf (bar), bars.startOf (bar + 4) };
}

void LaneEditor::showLineMenu (const AutomationKey& key, int index, Ticks at)
{
    const auto& points = pointsOf (key);
    const auto* value = values.find (key);
    juce::PopupMenu menu;

    if (index >= 0 && index + 1 < (int) points.size() && value != nullptr && ! value->isStepped())
    {
        const auto bend = points[(std::size_t) index].bend;
        const auto setBend = [this, key, index] (float wanted) { return [=, this]
        {
            auto now = pointsOf (key);
            if (index >= (int) now.size()) return;
            now[(std::size_t) index].bend = wanted;
            setCurve (workspace, key, std::move (now));
        }; };

        menu.addItem ("Straight line", true, bend == 0.0f, setBend (0.0f));
        menu.addItem ("Hold until the next point", true, bend >= 1.0f, setBend (notation::hold));
        menu.addSeparator();
    }

    const auto stretch = stretchAt (key, at);
    const auto name = [this] (TimeRange r) { return "bars " + barText (workspace.scene, r.start) + " to " + barText (workspace.scene, r.end); };
    const auto& copied = canvas.state.copiedCurve;
    menu.addItem ("Copy " + name (stretch), ! points.empty(), false, [this, key, stretch] { canvas.state.copiedCurve = ArrangementState::CopiedCurve { key, stretch }; });
    menu.addItem (copied ? "Paste " + name (copied->range) + " here" : juce::String ("Paste here"), copied.has_value(), false, [this, key, at = canvas.snapped (at, {})] { paste (key, at); });
    menu.addSeparator();
    menu.addItem ("Clear automation", ! points.empty(), false, [this, key] { setCurve (workspace, key, {}); });
    menu.showMenuAsync (menuAtPointer().withMinimumWidth (180).withStandardItemHeight (24));
}

void LaneEditor::paste (const AutomationKey& key, Ticks at)
{
    const auto& copied = canvas.state.copiedCurve;
    if (! copied) return;
    const auto done = workspace.session.apply ("Paste automation", "user", [&] (commands::Transaction& t)
        { return commands::copyAutomation (t, { copied->key.ref, copied->key.property }, copied->range.start, copied->range.end, { key.ref, key.property }, at); });
    if (! done) workspace.report (done.error());
}

//==============================================================================
Hint LaneEditor::hintAt (juce::Point<int> p, juce::ModifierKeys) const
{
    const auto hit = hitTest (p);
    const auto name = values.nameOf (hit.key);
    const auto& points = pointsOf (hit.key);
    const auto* lane = laneOf (hit.key);

    if (hit.part == Part::point)
    {
        const auto& point = points[(std::size_t) hit.index];
        return { name + ", bar " + barText (workspace.scene, point.at) + ", " + textFor (hit.key, point.level),
                 { { "Drag", "Move" }, { "Shift drag", "Fine" }, { "Double click", "Type value" }, { "Right click", "Delete" } } };
    }

    const auto t = canvas.state.axis.toTicks (p.x);
    const float level = lane == nullptr ? 0.0f : points.empty() || workspace.tool() == Tool::draw ? levelAt (*lane, (float) p.y) : ui::levelAt (points, t);
    const auto subject = name + ", bar " + barText (workspace.scene, t) + ", " + textFor (hit.key, level);
    if (workspace.tool() == Tool::draw) return { subject, { { "Drag", "Draw" }, { "Alt drag", "Ignore grid" }, { "Right drag", "Delete points" } } };
    if (hit.part == Part::line)         return { subject, { { "Drag", "Bend" }, { "Double click", "Add point" }, { "Right click", "Menu" } } };
    return { subject, { { "Double click", "Add point" }, { "Drag", "Select points" }, { shortcutText (Action::drawTool), "Draw" } } };
}

juce::MouseCursor LaneEditor::cursorAt (juce::Point<int> p) const
{
    const auto part = hitTest (p).part;
    if (part == Part::point)                    return juce::MouseCursor::PointingHandCursor;
    if (workspace.tool() == Tool::draw)         return juce::MouseCursor::CrosshairCursor;
    if (part == Part::line)                     return juce::MouseCursor::UpDownResizeCursor;
    return juce::MouseCursor::NormalCursor;
}

void setCurve (Workspace& workspace, const AutomationKey& key, std::vector<AutomationPoint> points)
{
    workspace.perform<commands::AutomationDraw> ({ { key.ref, key.property }, std::move (points) });
}
}
