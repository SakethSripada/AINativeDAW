#include "TimeRuler.h"
#include "ui/support/Snap.h"
#include "ui/support/TimeText.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
TimeRuler::TimeRuler (const Scene& s, const TimeAxis& a) : scene (s), axis (a)
{
    setOpaque (true);
    setTitle ("Ruler");
}

void TimeRuler::setLoop (TimeRange r, bool on)
{
    if (r == loop && on == isLoopOn) return;
    loop = r;
    isLoopOn = on;
    repaint();
}

void TimeRuler::setPlayhead (int x)
{
    if (x == playheadX) return;
    repaint (playheadX - 7, 0, 15, getHeight());
    playheadX = x;
    repaint (playheadX - 7, 0, 15, getHeight());
}

void TimeRuler::paint (juce::Graphics& g)
{
    const auto visible = g.getClipBounds();
    const auto height = (float) getHeight();
    g.fillAll (colour::recess);

    const auto& map = bars();
    const auto usual = map.changes().front().meter.bar();
    const int step = (int) (visibleGrid (usual, axis, usual, 12.0) / usual);
    int labelStep = step;
    while (axis.pixels (labelStep * usual) < 60.0) labelStep *= 2;

    if (step == 1 && axis.pixels (notation::ticksPerBeat) >= 14.0)
    {
        g.setColour (colour::outline);
        for (Ticks t = map.snapDown (std::max<Ticks> (0, axis.toTicks (visible.getX())), notation::ticksPerBeat); axis.toX (t) < visible.getRight(); t = map.next (t, notation::ticksPerBeat))
            g.fillRect ((float) juce::roundToInt (axis.toX (t)), height - 6.0f, 1.0f, 6.0f);
    }

    const int firstBar = map.barAt (std::max<Ticks> (0, axis.toTicks (visible.getX() - 40))) - 1;

    for (int bar = firstBar / labelStep * labelStep; axis.toX (map.startOf (bar + 1)) < visible.getRight(); bar += step)
    {
        const int x = juce::roundToInt (axis.toX (map.startOf (bar + 1)));
        const bool isLabelled = bar % labelStep == 0;
        const float length = isLabelled ? height - 9.0f : bar % (step * 2) == 0 ? 9.0f : 5.0f;
        g.setColour (isLabelled ? colour::thumb : colour::outline);
        g.fillRect ((float) x, height - length, 1.0f, length);
        if (! isLabelled) continue;
        g.setColour (bar % (labelStep * 2) == 0 ? colour::text2 : colour::text3);
        drawText (g, juce::String (bar + 1), TextStyle::small, { x + 5, getHeight() - 21, 40, 12 });
    }

    const auto drawRange = [&] (const TimeRange& range, float y, juce::Colour c) { drawPill (g, { (float) axis.toX (range.start), y, (float) axis.pixels (range.end - range.start), 3.0f }, c); };
    if (loop.end > loop.start) drawRange (loop, 2.0f, isLoopOn ? colour::on : colour::thumb);
    if (proposed) drawRange (*proposed, height - 4.0f, colour::proposal);

    if (end > 0 && axis.toX (end) < visible.getRight())
    {
        g.setColour (colour::ground.withAlpha (0.45f));
        g.fillRect (visible.withLeft (juce::jmax (visible.getX(), juce::roundToInt (axis.toX (end)))));
    }

    if (playheadX > -7)
    {
        juce::Path head;
        const auto x = (float) playheadX + 0.75f;
        head.startNewSubPath (x - 5.5f, height - 13.0f);
        head.lineTo (x + 5.5f, height - 13.0f);
        head.lineTo (x + 5.5f, height - 6.5f);
        head.lineTo (x, height - 1.0f);
        head.lineTo (x - 5.5f, height - 6.5f);
        head.closeSubPath();
        g.setColour (colour::select);
        g.fillPath (head.createPathWithRoundedCorners (2.0f));
    }
}

void TimeRuler::mouseDown (const juce::MouseEvent& e)
{
    pressedAt = juce::jmax<Ticks> (0, axis.toTicks (e.position.x));
    isDragging = false;
    if (onMenu && e.mods.isPopupMenu()) onMenu (pressedAt);
}

void TimeRuler::mouseDrag (const juce::MouseEvent& e)
{
    if (! showsLoop || e.mods.isPopupMenu() || (! isDragging && ! isRealDrag (e))) return;
    isDragging = true;
    const auto step = e.mods.isAltDown() ? 0 : grid;
    const auto now = juce::jmax<Ticks> (0, axis.toTicks (e.position.x));
    const TimeRange range { bars().snapDown (std::min (pressedAt, now), step), bars().snapUp (std::max (pressedAt, now), step) };
    if (range.end > range.start && onLoopChanged) onLoopChanged (range);
}

void TimeRuler::mouseUp (const juce::MouseEvent& e)
{
    if (! isDragging && ! e.mods.isPopupMenu() && e.mouseWasClicked() && e.getNumberOfClicks() == 1 && onLocate) onLocate (e.mods.isAltDown() ? pressedAt : bars().snap (pressedAt, juce::jmin (grid, notation::ticksPerBeat)));
    isDragging = false;
}

void TimeRuler::mouseDoubleClick (const juce::MouseEvent&)      { if (onLoopToggled) onLoopToggled(); }

void TimeRuler::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (onWheel) onWheel (e, wheel);
}

Hint TimeRuler::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (isDragging) return { "Loop, bar " + barText (bars(), loop.start) + ", " + lengthText (bars(), loop.end - loop.start), { { "Alt", "Ignore grid" } } };
    if (! showsLoop) return { "Bar " + barText (bars(), axis.toTicks (p.x)), { { "Click", "Play from here" }, { "Ctrl wheel", "Zoom" } } };
    return { "Bar " + barText (bars(), axis.toTicks (p.x)), { { "Click", "Play from here" }, { "Drag", "Set loop" }, { "Double click", "Loop on or off" }, { "Ctrl wheel", "Zoom" } } };
}
}
