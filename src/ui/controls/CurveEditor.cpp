#include "CurveEditor.h"
#include "ui/controls/Button.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr float pointReach = 8.0f, lineReach = 6.0f;            // how near the pointer has to be
constexpr int grids[] { 2, 3, 4, 6, 8, 12, 16, 24, 32 };

bool isHeld (const dsp::PointCurve::Point& p)                   { return p.bend >= 1.0f; }
}

CurveEditor::CurveEditor (juce::String name, float lowest, float highest) : low (lowest), high (highest)
{
    setTitle (name);
    setWantsKeyboardFocus (true);
    print = [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; };
}

void CurveEditor::setCurve (const dsp::PointCurve& c)
{
    if (drag || c == shown) return;
    shown = c;
    if (selected && *selected >= shown.points().size()) selected.reset();
    hovered = {};
    repaint();
}

juce::Point<float> CurveEditor::positionOf (double place, float value) const
{
    return { margin + (float) place * ((float) getWidth() - 2.0f * margin),
             margin + (high - value) / (high - low) * ((float) getHeight() - 2.0f * margin) };
}

double CurveEditor::placeAt (float x) const     { return juce::jlimit (0.0, 1.0, (double) (x - margin) / juce::jmax (1.0, (double) getWidth() - 2.0 * margin)); }

float CurveEditor::valueAt (float y) const
{
    return juce::jlimit (low, high, high - (y - margin) / juce::jmax (1.0f, (float) getHeight() - 2.0f * margin) * (high - low));
}

double CurveEditor::snapped (double place, juce::ModifierKeys mods) const
{
    return mods.isAltDown() ? place : std::round (place * grid) / grid;
}

CurveEditor::Hit CurveEditor::hitTest (juce::Point<float> p) const
{
    const auto& points = shown.points();
    Hit nearest;
    float distance = pointReach;

    // Of points on top of each other the last is reached to the right and the first to the left.
    for (std::size_t i = 0; i < points.size(); ++i)
        if (const auto at = positionOf (points[i].at, points[i].value); at.getDistanceFrom (p) < distance || (nearest.part == Part::point && at.getDistanceFrom (p) == distance && p.x >= at.x))
        {
            nearest = { Part::point, i };
            distance = at.getDistanceFrom (p);
        }

    if (nearest.part != Part::none) return nearest;

    const double place = placeAt (p.x);
    if (std::abs (positionOf (place, shown.valueAt (place)).y - p.y) > lineReach) return {};
    for (std::size_t i = 0; i + 1 < points.size(); ++i)
        if (place >= points[i].at && place < points[i + 1].at) return { Part::line, i };
    return {};
}

//==============================================================================
void CurveEditor::show (Points points)
{
    shown = dsp::PointCurve (std::move (points));
    if (drag) drag->hasChanged = true;
    if (onChange) onChange (shown);
    repaint();
}

void CurveEditor::changeOnce (Points points)
{
    if (onBegin) onBegin();
    show (std::move (points));
    if (onEnd) onEnd (true);
}

void CurveEditor::cancelDrag()
{
    if (! drag) return;
    const auto was = std::exchange (drag, std::nullopt);
    shown = dsp::PointCurve (was->before);
    if (onEnd) onEnd (false);
    repaint();
}

void CurveEditor::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    const auto hit = hitTest (e.position);

    if (e.mods.isPopupMenu())
    {
        if (hit.part == Part::point) removePoint (hit.index);
        else                         showMenu (hit);
        return;
    }

    const bool isDrawing = e.mods.isCommandDown();
    selected = hit.part == Part::point && ! isDrawing ? std::optional (hit.index) : std::nullopt;
    repaint();
    if (hit.part == Part::none && ! isDrawing) return;

    drag = Drag { hit, shown.points(), isDrawing };
    if (onBegin) onBegin();
    if (isDrawing) drawSteps (e);
}

void CurveEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (! drag) return;
    if (drag->isDrawing)                                                return drawSteps (e);
    if (! drag->hasChanged && e.getDistanceFromDragStart() < 3)         return;
    if (drag->hit.part == Part::point) movePoint (e);
    else                               bendLine (e);
}

void CurveEditor::mouseUp (const juce::MouseEvent&)
{
    const auto was = std::exchange (drag, std::nullopt);
    if (was && onEnd) onEnd (was->hasChanged);
}

void CurveEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (hitTest (e.position).part != Part::point && ! e.mods.isPopupMenu()) addPoint (e.position, e.mods);
}

/** Between its neighbours. The ends of the curve stay at the ends. */
void CurveEditor::movePoint (const juce::MouseEvent& e)
{
    auto points = drag->before;
    const auto i = drag->hit.index;
    auto& p = points[i];
    const auto start = positionOf (p.at, p.value);
    const auto moved = e.getOffsetFromDragStart().toFloat() * (e.mods.isShiftDown() ? 0.1f : 1.0f);

    const bool isEnd = (i == 0 && p.at <= 0.0) || (i + 1 == points.size() && p.at >= 1.0);
    if (! isEnd && std::abs (moved.x) >= 1.0f)
        p.at = juce::jlimit (i > 0 ? points[i - 1].at : 0.0, i + 1 < points.size() ? points[i + 1].at : 1.0, snapped (placeAt (start.x + moved.x), e.mods));

    p.value = valueAt (start.y + moved.y);
    if (! e.mods.isAltDown() && ! e.mods.isShiftDown() && std::abs (positionOf (p.at, p.value).y - positionOf (p.at, 0.0f).y) < 3.0f) p.value = juce::jlimit (low, high, 0.0f);
    show (std::move (points));
}

/** Up is up, whichever way the line goes. One that is held moves with its point instead. */
void CurveEditor::bendLine (const juce::MouseEvent& e)
{
    auto points = drag->before;
    auto& p = points[drag->hit.index];
    const auto& next = points[drag->hit.index + 1];
    const float up = -(float) e.getDistanceFromDragStartY() / (float) getHeight() * (e.mods.isShiftDown() ? 0.1f : 1.0f);

    if (isHeld (p) || std::abs (p.value - next.value) < 0.001f)
        p.value = juce::jlimit (low, high, p.value + up * (high - low));
    else
    {
        p.bend = juce::jlimit (-0.98f, 0.98f, p.bend + (next.value > p.value ? -up : up) * 1.6f);
        if (std::abs (p.bend) < 0.03f) p.bend = 0.0f;
    }

    show (std::move (points));
}

/** Gives each part of the grid that the pointer crosses one held value. */
void CurveEditor::drawSteps (const juce::MouseEvent& e)
{
    auto points = shown.points();
    const int step = juce::jlimit (0, grid - 1, (int) (placeAt (e.position.x) * grid)), last = drag->lastStep < 0 ? step : drag->lastStep;
    const float value = valueAt (e.position.y);
    drag->lastStep = step;

    for (int s = juce::jmin (step, last); s <= juce::jmax (step, last); ++s)
    {
        const double from = (double) s / grid, to = (double) (s + 1) / grid;
        const float after = shown.valueAt (to);
        const bool isLast = s + 1 == grid;
        std::erase_if (points, [&] (auto& p) { return p.at >= from - 1.0e-9 && (p.at < to - 1.0e-9 || isLast); });

        // What comes after the step goes on as it was.
        if (! isLast && std::none_of (points.begin(), points.end(), [&] (auto& p) { return std::abs (p.at - to) < 1.0e-9; }))
        {
            const auto& old = shown.points();
            const auto start = std::find_if (old.rbegin(), old.rend(), [&] (auto& p) { return p.at <= to; });
            points.push_back ({ to, after, start != old.rend() ? start->bend : 1.0f });
        }

        points.push_back ({ from, value, 1.0f });
        std::stable_sort (points.begin(), points.end(), [] (auto& a, auto& b) { return a.at < b.at; });
        if (points.size() <= dsp::PointCurve::maxPoints) shown = dsp::PointCurve (points);
        else points = shown.points();
    }

    show (std::move (points));
}

void CurveEditor::addPoint (juce::Point<float> at, juce::ModifierKeys mods)
{
    auto points = shown.points();
    if (points.size() >= dsp::PointCurve::maxPoints) return;

    const double place = snapped (placeAt (at.x), mods);
    const auto after = std::find_if (points.begin(), points.end(), [&] (auto& p) { return p.at > place; });
    selected = (std::size_t) (after - points.begin());
    points.insert (after, { place, valueAt (at.y), 0.0f });
    changeOnce (std::move (points));
}

void CurveEditor::removePoint (std::size_t index)
{
    auto points = shown.points();
    if (points.size() < 2) return;
    points.erase (points.begin() + (std::ptrdiff_t) index);
    selected.reset();
    changeOnce (std::move (points));
}

bool CurveEditor::keyPressed (const juce::KeyPress& key)
{
    if (! selected || drag) return false;
    const auto index = *selected;

    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
    {
        removePoint (index);
        return true;
    }

    const int across = key.isKeyCode (juce::KeyPress::rightKey) ? 1 : key.isKeyCode (juce::KeyPress::leftKey) ? -1 : 0;
    const int up = key.isKeyCode (juce::KeyPress::upKey) ? 1 : key.isKeyCode (juce::KeyPress::downKey) ? -1 : 0;
    if (across == 0 && up == 0) return false;

    auto points = shown.points();
    auto& p = points[index];
    if (up != 0) p.value = juce::jlimit (low, high, p.value + (float) up * (high - low) * (key.getModifiers().isShiftDown() ? 0.005f : 0.05f));

    const bool isEnd = (index == 0 && p.at <= 0.0) || (index + 1 == points.size() && p.at >= 1.0);
    if (across != 0 && ! isEnd)
        p.at = juce::jlimit (index > 0 ? points[index - 1].at : 0.0, index + 1 < points.size() ? points[index + 1].at : 1.0,
                             (across > 0 ? std::floor (p.at * grid + 1.0e-6) + 1.0 : std::ceil (p.at * grid - 1.0e-6) - 1.0) / grid);
    changeOnce (std::move (points));
    return true;
}

void CurveEditor::showMenu (Hit hit)
{
    juce::PopupMenu menu, gridMenu;

    if (hit.part == Part::line)
    {
        const auto setBend = [this, i = hit.index] (float bend) { auto points = shown.points(); if (i < points.size()) { points[i].bend = bend; changeOnce (std::move (points)); } };
        const auto now = shown.points()[hit.index].bend;
        menu.addItem ("Straight", true, now == 0.0f, [setBend] { setBend (0.0f); });
        menu.addItem ("Hold until the next point", true, now >= 1.0f, [setBend] { setBend (1.0f); });
        menu.addSeparator();
    }

    for (int n : grids) gridMenu.addItem ("1/" + juce::String (n), true, n == grid, [this, n] { setGrid (n); });
    menu.addSubMenu ("Grid", gridMenu);
    menu.addItem ("Reverse", [this]
    {
        // The bend belongs to the line, which now starts at its other end.
        const auto& old = shown.points();
        Points points;
        for (std::size_t i = old.size(); i-- > 0;) points.push_back ({ 1.0 - old[i].at, old[i].value, i > 0 ? isHeld (old[i - 1]) ? 1.0f : -old[i - 1].bend : 0.0f });
        changeOnce (std::move (points));
    });
    menu.addItem ("Turn upside down", [this]
    {
        auto points = shown.points();
        for (auto& p : points) p.value = low + high - p.value;
        changeOnce (std::move (points));
    });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (180).withStandardItemHeight (24).withDeletionCheck (*this));
}

//==============================================================================
void CurveEditor::mouseMove (const juce::MouseEvent& e)
{
    const auto hit = hitTest (e.position);
    if (std::exchange (hovered, hit) != hit) repaint();
    setMouseCursor (hit.part == Part::point ? juce::MouseCursor::PointingHandCursor : hit.part == Part::line ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

void CurveEditor::mouseExit (const juce::MouseEvent&)           { hovered = {}; repaint(); }

juce::String CurveEditor::describe (std::size_t point) const
{
    const auto& p = shown.points()[point];
    return getTitle() + ", " + print (p.value) + " at " + juce::String (juce::roundToInt (p.at * 1000.0) / 10.0) + " %";
}

Hint CurveEditor::hintAt (juce::Point<int> at, juce::ModifierKeys)
{
    const auto draw = juce::ModifierKeys::commandModifier == juce::ModifierKeys::ctrlModifier ? "Ctrl drag" : "Cmd drag";
    const auto hit = drag ? drag->hit : hitTest (at.toFloat());
    if (hit.part == Part::point && hit.index < shown.points().size())
        return { describe (hit.index), { { "Drag", "Move" }, { "Shift drag", "Fine" }, { "Alt drag", "Ignore grid" }, { "Right click", "Delete" } } };
    if (hit.part == Part::line) return { getTitle(), { { "Drag", "Bend" }, { "Double click", "Add point" }, { draw, "Draw steps" }, { "Right click", "Menu" } } };
    return { getTitle(), { { "Double click", "Add point" }, { draw, "Draw steps" }, { "Right click", "Grid" } } };
}

void CurveEditor::paint (juce::Graphics& g)
{
    drawSunk (g, getLocalBounds().toFloat(), size::radiusControl);

    const PixelGrid pixels (g);
    const auto left = positionOf (0, high), right = positionOf (1, low);
    g.setColour (colour::lineBar);
    for (int i = 0; i <= grid; ++i) g.fillRect (pixels.down (positionOf ((double) i / grid, 0).x, left.y, right.y - left.y));
    g.setColour (colour::line);
    const float base = juce::jlimit (low, high, 0.0f);
    g.fillRect (pixels.across (left.x, positionOf (0, base).y, right.x - left.x));

    juce::Path path;
    for (float x = left.x; x <= right.x; x += 0.5f)
    {
        const auto at = positionOf (0, shown.valueAt (placeAt (x)));
        if (x == left.x) path.startNewSubPath (x, at.y);
        else             path.lineTo (x, at.y);
    }

    const auto tint = isEnabled() ? colour : colour::valueOff;
    drawCurve (g, path, tint, left.y, right.y);

    for (std::size_t i = 0; i < shown.points().size(); ++i)
    {
        const auto& p = shown.points()[i];
        const bool isLit = selected == i || (hovered == Hit { Part::point, i });
        drawHandle (g, positionOf (p.at, p.value), isLit ? colour::text : tint, isLit ? 9.0f : 7.0f);
    }

    drawFocusRing (g, *this, getLocalBounds().toFloat());
}
}
