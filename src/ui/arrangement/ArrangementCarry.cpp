#include "ArrangementCanvas.h"

/** Many clips that are dragged at once: only their pictures move until the pointer rests. */
namespace daw::ui
{
void ArrangementCanvas::carry (const std::vector<int>& clips, bool areCopies)
{
    carried.emplace();
    carried->clips = { clips.begin(), clips.end() };
    carried->areCopies = areCopies;
}

void ArrangementCanvas::carryTo (Ticks distance, int track)
{
    if (! carried) return;
    repaintCarried();
    carried->distance.to ((double) distance, motion::time::snap);
    carried->track = track;
    repaintCarried();
}

void ArrangementCanvas::carriedArrived (const std::vector<int>& clips, Ticks distance)
{
    if (! carried) return;
    carried->clips = { clips.begin(), clips.end() };
    carried->areCopies = false;
    carried->arrived = distance;
}

void ArrangementCanvas::endCarrying()
{
    if (! carried) return;
    repaintCarried();
    carried->distance.jump ((double) carried->arrived);         // where they are drawn from now on
    repaintCarried();
    carried.reset();
}

template <class Use>
void ArrangementCanvas::eachCarried (Use&& use) const
{
    auto axis = state.axis;
    axis.origin -= carried->distance.value() - (double) carried->arrived;
    const auto* other = carried->track != 0 ? layout.rowOf (carried->track) : nullptr;

    for (auto& row : layout.rows())
    {
        const auto& shown = other != nullptr ? *other : row;
        if (shown.bottom() <= state.top() || shown.y >= state.top() + getHeight()) continue;

        for (auto& block : layout.blocks (layout.indexOf (row)))
        {
            if (! carried->clips.contains (block.clip)) continue;
            const auto area = areaOf (shown, block, axis);
            if (area.getRight() >= 0.0f && area.getX() <= (float) getWidth()) use (block, area, axis);
        }
    }
}

void ArrangementCanvas::repaintCarried()
{
    juce::Rectangle<int> all;
    eachCarried ([&] (auto&, juce::Rectangle<float> area, auto&) { all = all.getUnion (area.getSmallestIntegerContainer().expanded (2)); });
    repaint (all);
}

void ArrangementCanvas::paintCarried (juce::Graphics& g, juce::Rectangle<int> visible)
{
    eachCarried ([&] (auto& block, juce::Rectangle<float> area, const TimeAxis& axis)
    {
        if (area.intersects (visible.toFloat())) painter.paint (g, workspace.scene, block, area, axis, visible, styleOf (block));
    });
}
}
