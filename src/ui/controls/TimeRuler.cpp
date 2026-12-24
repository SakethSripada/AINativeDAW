#include "TimeRuler.h"
#include "ui/support/Snap.h"
#include "ui/support/TimeText.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
namespace
{
/** Less than this is the shake of a click, also for hands that press slowly. */
constexpr int leastDrag = 6;
}

/** Sets the loop. A press that goes nowhere moves the playhead instead. */
class TimeRuler::LoopDrag final : public CanvasDrag
{
public:
    LoopDrag (TimeRuler& r, const juce::MouseEvent& e) : ruler (r), pressedAt (juce::jmax<Ticks> (0, r.axis.toTicks (e.position.x))), mods (e.mods), clicks (e.getNumberOfClicks()) {}

    void move (const juce::MouseEvent& e) override
    {
        if (! isActive && e.getDistanceFromDragStart() < leastDrag) return;
        if (! std::exchange (isActive, true) && ruler.rememberLoop) setBack = ruler.rememberLoop();
        const auto& bars = ruler.bars();
        const auto step = e.mods.isAltDown() || ! ruler.grid ? 0 : ruler.grid();
        const auto now = juce::jmax<Ticks> (0, ruler.axis.toTicks (e.position.x));
        TimeRange range { bars.snap (std::min (pressedAt, now), step), bars.snap (std::max (pressedAt, now), step) };

        // Both ends at one line would loop nothing, so it is what the pointer is in.
        if (range.end <= range.start && step > 0) range = { bars.snapDown (now, step), bars.next (bars.snapDown (now, step), step) };
        if (range.end <= range.start || range == set) return;
        set = range;
        if (ruler.onLoopChanged) ruler.onLoopChanged (range);
    }

    void finish() override
    {
        if (! isActive && clicks == 1) ruler.locate (pressedAt, mods);
        isFinished = true;
    }

    ~LoopDrag() override
    {
        if (setBack && ! isFinished) setBack();
    }

    juce::String describe() const override
    {
        return isActive ? "Loop, bar " + barText (ruler.bars(), set.start) + ", " + lengthText (ruler.bars(), set.end - set.start) : juce::String();
    }

    Edges edges() const override        { return Edges::sideways; }

private:
    TimeRuler& ruler;
    TimeRange set;
    std::function<void()> setBack;
    Ticks pressedAt;
    juce::ModifierKeys mods;
    int clicks;
    bool isActive = false, isFinished = false;
};

/** Takes the playhead along. */
class TimeRuler::PlayheadDrag final : public CanvasDrag
{
public:
    explicit PlayheadDrag (TimeRuler& r) : ruler (r) {}

    void move (const juce::MouseEvent& e) override
    {
        isActive = isActive || e.getDistanceFromDragStart() >= leastDrag;
        const auto wanted = ruler.axis.toTicks (isActive ? e.position.x : e.mouseDownPosition.x);
        if (std::exchange (last, wanted) != wanted) ruler.locate (wanted, e.mods);
    }

    juce::String describe() const override      { return isActive ? "Bar " + barText (ruler.bars(), std::max<Ticks> (0, last)) : juce::String(); }
    Edges edges() const override                { return Edges::sideways; }

private:
    TimeRuler& ruler;
    Ticks last = -1;
    bool isActive = false;
};

//==============================================================================
TimeRuler::TimeRuler (const Scene& s, Timeline& t, const TimeAxis& a) : scene (s), timeline (t), axis (a)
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
    g.fillAll (color::recess);

    const auto& map = bars();
    const auto usual = map.changes().front().meter.bar();
    const int step = (int) (visibleGrid (usual, axis, usual, 12.0) / usual);
    int labelStep = step;
    while (axis.pixels (labelStep * usual) < 60.0) labelStep *= 2;

    if (step == 1 && axis.pixels (notation::ticksPerBeat) >= 14.0)
    {
        g.setColour (color::outline);
        for (Ticks t = map.snapDown (std::max<Ticks> (0, axis.toTicks (visible.getX())), notation::ticksPerBeat); axis.toX (t) < visible.getRight(); t = map.next (t, notation::ticksPerBeat))
            g.fillRect ((float) juce::roundToInt (axis.toX (t)), height - 6.0f, 1.0f, 6.0f);
    }

    const int firstBar = map.barAt (std::max<Ticks> (0, axis.toTicks (visible.getX() - 40))) - 1;

    for (int bar = firstBar / labelStep * labelStep; axis.toX (map.startOf (bar + 1)) < visible.getRight(); bar += step)
    {
        const int x = juce::roundToInt (axis.toX (map.startOf (bar + 1)));
        const bool isLabeled = bar % labelStep == 0;
        const float length = isLabeled ? height - 9.0f : bar % (step * 2) == 0 ? 9.0f : 5.0f;
        g.setColour (isLabeled ? color::thumb : color::outline);
        g.fillRect ((float) x, height - length, 1.0f, length);
        if (! isLabeled) continue;
        g.setColour (bar % (labelStep * 2) == 0 ? color::text2 : color::text3);
        drawText (g, juce::String (bar + 1), TextStyle::small, { x + 5, getHeight() - 21, 40, 12 });
    }

    // Said where there is room for it before the next number.
    if (repeatsFrom > 0)
        for (const char* text : { "Repeats to the end of the clip", "Repeats" })
        {
            const int x = juce::roundToInt (axis.toX (repeatsFrom)) + 26, width = juce::roundToInt (textWidth (text, TextStyle::small)) + 4;
            if (width + 34 > axis.pixels (labelStep * usual)) continue;
            g.setColour (color::text3);
            drawText (g, text, TextStyle::small, { x, getHeight() - 21, width, 12 });
            break;
        }

    const auto drawRange = [&] (const TimeRange& range, float y, juce::Colour c) { drawPill (g, { (float) axis.toX (range.start), y, (float) axis.pixels (range.end - range.start), 3.0f }, c); };
    if (loop.end > loop.start) drawRange (loop, 2.0f, isLoopOn ? color::on : color::thumb);
    if (proposed) drawRange (*proposed, height - 4.0f, color::proposal);

    if (end > 0 && axis.toX (end) < visible.getRight())
    {
        g.setColour (color::ground.withAlpha (0.45f));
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
        g.setColour (color::select);
        g.fillPath (head.createPathWithRoundedCorners (2.0f));
    }
}

/** On the beat even where the grid is coarser, because listening starts anywhere. */
void TimeRuler::locate (Ticks t, juce::ModifierKeys mods) const
{
    const auto at = juce::jmax<Ticks> (0, t);
    timeline.followAgain();
    if (onLocate) onLocate (mods.isAltDown() || ! grid ? at : bars().snap (at, juce::jmin (grid(), notation::ticksPerBeat)));
}

void TimeRuler::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        if (onMenu) onMenu (juce::jmax<Ticks> (0, axis.toTicks (e.position.x)));
        return;
    }

    if (isInLoopHalf (e.getPosition())) timeline.press (std::make_unique<LoopDrag> (*this, e), e);
    else                                timeline.press (std::make_unique<PlayheadDrag> (*this), e);
}

void TimeRuler::mouseDrag (const juce::MouseEvent& e)           { timeline.drag (e); }
void TimeRuler::mouseUp (const juce::MouseEvent& e)             { timeline.release (e); }
void TimeRuler::mouseDoubleClick (const juce::MouseEvent&)      { if (onWholeSong) onWholeSong(); }

Hint TimeRuler::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (const auto* drag = timeline.current(); drag != nullptr && isMouseButtonDown()) return { drag->describe(), { { "Alt", "Ignore grid" } } };
    const auto place = "Bar " + barText (bars(), axis.toTicks (p.x));
    if (isInLoopHalf (p)) return { place, { { "Drag", "Set loop" }, { "Click", "Play from here" }, { "Double click", "Loop the song" }, { "Ctrl wheel", "Zoom" } } };
    return { place, { { "Click", "Play from here" }, { "Drag", "Move the playhead" }, { "Ctrl wheel", "Zoom" } } };
}
}
