#include "NotesView.h"
#include "ui/support/Snap.h"

/** Where the parts of the note editor are, and what they look at. */
namespace daw::ui
{
NotesToShow NotesView::whatToShow() const
{
    NotesToShow s { state.rows, canvas.notes() };
    const auto* p = state.shown.item();
    if (p == nullptr) return s;
    if (state.showsGhosts) s.others = &p->notes;
    s.length = p->length;
    s.end = state.shown.end();
    s.bar = state.shown.bar();
    if (state.grid > 0) s.step = state.grid;
    if (const auto* t = workspace.scene.track (shownTrack)) s.root = t->root;
    s.width = canvas.getWidth();
    s.height = canvas.getHeight() - horizontal.getHeight();
    return s;
}

/** At once, for another pattern. Within one the view travels, see Timeline. */
void NotesView::look (NotesPlace place)
{
    state.axis = place.axis;
    state.scrollY = place.scrollY;
}

void NotesView::reveal (const Destination& d)
{
    if (audio.isVisible() || state.shown.item() == nullptr) return;
    if (d.range) lookAt (d.range->start);
    if (! d.pitch || ! state.rows.isShown (*d.pitch) || canvas.getWidth() < 50) return;

    const double y = state.rows.yOf (*d.pitch);
    if (y < state.scrollY || y + state.rows.height > state.scrollY + canvas.getHeight()) canvas.timeline.travel (state.axis, y - canvas.getHeight() / 2.0);
}

/** Brings a time into view, if it isn't: at a quarter of the width, with notes to be seen. */
void NotesView::lookAt (Ticks t)
{
    // Not laid out yet, or a pattern that wasn't open before: resized() has the size to place it.
    wanted = t;
    if (needsPlace || canvas.getWidth() < 50) return;

    const double x = state.axis.toX (snap::down (*std::exchange (wanted, {}), juce::jmax<Ticks> (1, state.shown.bar())));
    if (x >= 0.0 && x < canvas.getWidth() * 0.9) return;
    auto show = whatToShow();
    show.at = t;
    canvas.timeline.view.stop();
    look (placeFor (show));
    viewMoved();
}

void NotesView::updateLimits()
{
    canvas.timeline.view.maxY = juce::jmax (0, state.rows.totalHeight() - canvas.getHeight());
    state.scrollY = juce::jlimit (0.0, canvas.timeline.view.maxY, state.scrollY);
    vertical.setRangeLimits (0.0, state.rows.totalHeight(), juce::dontSendNotification);
    vertical.setCurrentRange (state.scrollY, canvas.getHeight(), juce::dontSendNotification);
    const double shown = canvas.getWidth() * state.axis.ticksPerPixel;
    horizontal.setRangeLimits (0.0, juce::jmax ((double) state.shown.end() + 40.0 * state.axis.ticksPerPixel, state.axis.origin + shown), juce::dontSendNotification);
    horizontal.setCurrentRange (state.axis.origin, shown, juce::dontSendNotification);
}

void NotesView::viewMoved()
{
    updateLimits();
    for (auto* c : std::initializer_list<juce::Component*> { &keys, &ruler, &velocity }) c->repaint();
    canvas.viewMoved();
    updateHidden();
}

/** Arrows to the notes that are above or below what can be seen. */
void NotesView::updateHidden()
{
    if (canvas.getHeight() <= 0 || ! canvas.isVisible()) { above.setCount (0); below.setCount (0); return; }
    const auto [up, down] = notesBeyond (whatToShow(), { state.axis, state.scrollY });
    above.setCount (up);
    below.setCount (down);
    const auto grid = canvas.getBounds();
    constexpr int height = 20, margin = 6;
    above.setBounds (juce::Rectangle<int> (above.idealWidth(), height).withCentre ({ grid.getCentreX(), grid.getY() + margin + height / 2 }));
    below.setBounds (juce::Rectangle<int> (below.idealWidth(), height).withCentre ({ grid.getCentreX(), grid.getBottom() - margin - 12 - height / 2 }));
}

//==============================================================================
void NotesView::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().withTrimmedTop (size::toolbar);
    g.fillAll (color::raised);

    if (shownPattern == 0)
    {
        g.setColour (color::grouped);
        g.fillRect (area);
        return;
    }

    g.setColour (color::recess);
    g.fillRect (area.removeFromTop (rulerHeight).withWidth (keysWidth));
    g.setColour (state.grid == 0 ? color::textOff : color::text2);
    drawIcon (g, Icon::magnet, magnetArea.toFloat(), 14.0f);
}

void NotesView::resized()
{
    auto area = getLocalBounds();
    audio.setBounds (area);
    auto bar = area.removeFromTop (size::toolbar).withSizeKeepingCentre (getWidth() - 2 * size::inset, size::controlHeight);
    empty.setBounds (area);
    patternBar.setBounds (bar.removeFromLeft (PatternBar::idealWidth));
    bar.removeFromLeft (size::groupGap);

    if (laneChoice.isVisible())
    {
        laneChoice.setBounds (bar.removeFromLeft (116));
        bar.removeFromLeft (8);
    }

    tools.setBounds (bar.removeFromLeft (tools.idealWidth()));
    bar.removeFromLeft (size::groupGap);
    magnetArea = bar.removeFromLeft (14);
    bar.removeFromLeft (6);
    snapChoice.setBounds (bar.removeFromLeft (80));
    bar.removeFromLeft (size::groupGap);
    keyChoice.setBounds (bar.removeFromLeft (86));
    bar.removeFromLeft (size::relatedGap);
    fold.setBounds (bar.removeFromLeft (fold.idealWidth()));
    bar.removeFromLeft (size::relatedGap);
    if (ghosts.isVisible()) ghosts.setBounds (bar.removeFromLeft (ghosts.idealWidth()));
    quantize.setBounds (bar.removeFromRight (quantize.idealWidth()));
    bar.removeFromRight (size::relatedGap);
    noteTools.setBounds (bar.removeFromRight (noteTools.idealWidth()));
    bar.removeFromRight (size::relatedGap);
    listen.setBounds (bar.removeFromRight (26));
    bar.removeFromRight (size::relatedGap);
    swing.setBounds (bar.removeFromRight (swing.idealWidth()));

    ruler.setBounds (area.removeFromTop (rulerHeight).withTrimmedLeft (keysWidth));

    laneSpace = isLaneOpen() ? laneHeight : VelocityLane::foldedHeight;
    laneTop.jump (laneSpace);
    placeLane();
    placeGrid (true);
}

/** Between the ruler and the lane. The middle stays where it is when the whole view gets another height, and the top
    when only the lane does. */
void NotesView::placeGrid (bool keepsMiddle)
{
    auto area = getLocalBounds().withTop (ruler.getBottom()).withTrimmedBottom (laneSpace);
    if (keepsMiddle) state.scrollY += (canvas.getHeight() - area.getHeight()) / 2.0;
    keys.setBounds (area.removeFromLeft (keysWidth));
    canvas.setBounds (area);
    vertical.setBounds (area.removeFromRight (12));
    horizontal.setBounds (area.removeFromBottom (12));

    if (needsPlace && state.shown.pattern() != 0 && canvas.getWidth() >= 50)
    {
        needsPlace = false;
        auto show = whatToShow();
        show.at = std::exchange (wanted, {});
        look (placeFor (show));
    }

    viewMoved();
}

void NotesView::placeLane()
{
    const int visible = juce::roundToInt (laneTop.value());
    velocity.setBounds (keysWidth - laneLead, getHeight() - visible, getWidth() - keysWidth + laneLead, visible);
    velocityHeader.setBounds (0, getHeight() - visible, keysWidth - laneLead, visible);
    velocityHeader.setOpen (isLaneOpen());
}

void NotesView::openLane (bool shouldOpen)
{
    if (isLaneOpen() == shouldOpen) return;
    chosenOpen = shouldOpen;
    const int height = shouldOpen ? laneHeight : VelocityLane::foldedHeight;
    laneTop.to (height, motion::time::panel);

    // Going down, the lane uncovers a grid that is there already.
    if (! shouldOpen || ! laneTop.isMoving())
    {
        laneSpace = height;
        placeGrid (false);
    }
    placeLane();
}

void NotesView::setLaneHeight (int height)
{
    chosenOpen = height >= leastLane;
    if (*chosenOpen) laneHeight = juce::jlimit (leastLane, juce::jmin (mostLane, juce::jmax (leastLane, getHeight() / 2)), height);
    laneSpace = *chosenOpen ? laneHeight : VelocityLane::foldedHeight;
    laneTop.jump (laneSpace);
    placeLane();
    placeGrid (false);
}
}
