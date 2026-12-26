#include "StepsView.h"
#include "ui/support/Snap.h"
#include "ui/support/TimeText.h"
#include "ui/support/TrackMenu.h"

namespace daw::ui
{
StepsView::StepsView (Workspace& w)
    : workspace (w), patternActions (w), patternBar (w, laneNotes), swing (w, laneNotes), canvas (w, laneNotes, layout, axis, scrollY),
      velocity (w, laneNotes, canvas.timeline, [this] (Ticks t) { return stemOf (t); })
{
    setTitle ("Steps");
    setOpaque (true);

    for (auto* c : std::initializer_list<juce::Component*> { &toolRow, &canvas, &velocity, &vertical, &horizontal }) addAndMakeVisible (c);
    toolRow.add (patternBar,   { .group = 0, .importance = 4 });
    toolRow.add (lengthChoice, { .group = 1, .importance = 3, .width = 70, .label = "Length" });
    toolRow.add (stepChoice,   { .group = 2, .importance = 2, .width = 62, .label = "Step" });
    toolRow.add (swing,        { .group = 3, .importance = 1 });
    for (auto* choice : { &lengthChoice, &stepChoice })
    {
        choice->setReasonWhenDisabled ("Choose a track with a sound first");
        choice->setTextWhenNone ("None");
    }
    addChildComponent (empty);
    for (auto* bar : { &vertical, &horizontal })
    {
        bar->setAutoHide (true);
        bar->addListener (this);
    }
    canvas.timeline.onMoved = [this] { viewMoved(); };
    canvas.onRename = [this] (int track) { askForTrackName (workspace, *this, track); };

    stepChoice.setItems ({ { 1920, "1/8" }, { 1280, "1/8T" }, { 960, "1/16" }, { 640, "1/16T" }, { 480, "1/32" } });
    stepChoice.onChange = [this] (int ticks) { layout.step = ticks; update(); };
    lengthChoice.onChange = [this] (int ticks) { 
        if (shownPattern == newNumber) workspace.setLoopOfNewClip (ticks);
        else workspace.setProperty ({ Kind::pattern, shownPattern }, "len", toJuce (notation::printTicks (ticks)));
    };

    workspace.addListener (this);
    workspace.selection.addListener (this);
    workspace.clock.add (*this);
    update();
}

StepsView::~StepsView()
{
    workspace.clock.remove (*this);
    workspace.selection.removeListener (this);
    workspace.removeListener (this);
}

/** The stem of a step is in its middle, and those of its repeats in the middle of theirs. */
float StepsView::stemOf (Ticks t) const
{
    const int step = steps::indexOf (t, layout.step);
    int repeats = 1;

    if (const auto* p = laneNotes.item())
        if (const auto lane = p->notes.find (laneNotes.track()); lane != p->notes.end())
            repeats = juce::jmax (1, (int) std::count_if (lane->second.begin(), lane->second.end(), [&] (auto& n) { return steps::indexOf (n.start, layout.step) == step; }));

    const auto within = (float) (t - step * layout.step) / (float) layout.step + 0.5f / (float) repeats;
    return (float) (layout.xOf (step) - canvas.scrollX()) + (float) layout.cellWidth * within;
}

void StepsView::sceneChanged (int parts)
{
    if (parts == Scene::clips)
    {
        patternBar.update();
        if (usageText (workspace, shownPattern) != shownUsage) repaint (getLocalBounds().removeFromTop (size::toolbar));
        return;
    }

    if (parts == Scene::mixer) return canvas.repaint();
    update();
}

void StepsView::selectionChanged()
{
    laneNotes.update();
    if (laneNotes.pattern() != shownPattern) return update();
    velocity.repaint();
    canvas.repaint();
    repaint (laneHeader);
}

void StepsView::update()
{
    laneNotes.update();
    const auto* p = laneNotes.item();
    shownPattern = p != nullptr ? p->number : 0;
    const bool isOpen = p != nullptr;
    layout.length = isOpen ? p->length : 0;
    const auto meter = workspace.scene.barsIn (shownPattern).changes().front().meter;
    layout.bar = meter.bar();
    layout.beat = meter.beat();

    for (auto* c : std::initializer_list<juce::Component*> { &canvas, &velocity, &vertical, &horizontal }) c->setVisible (isOpen);
    for (auto* choice : { &lengthChoice, &stepChoice }) choice->setEnabled (isOpen);
    if (! isOpen) lengthChoice.setItems ({});

    if (isOpen)
    {
        const auto bar = layout.bar;
        const auto bars = workspace.scene.barsIn (shownPattern);
        std::vector<Dropdown::Item> lengths { { (int) bar / 2, lengthText (bars, bar / 2) } };
        for (int count : { 1, 2, 4, 8, 16 }) lengths.push_back ({ (int) bar * count, lengthText (bars, bar * count) });
        if (std::none_of (lengths.begin(), lengths.end(), [&] (auto& i) { return i.id == p->length; })) lengths.push_back ({ (int) p->length, lengthText (bars, p->length), {}, true });
        lengthChoice.setItems (std::move (lengths));
        lengthChoice.setSelected ((int) p->length);
        stepChoice.setSelected ((int) layout.step);
        empty.setVisible (false);
    }
    else if (workspace.selection.track() <= 0)
    {
        empty.show ("No track");
    }
    else
    {
        showEmpty (empty, workspace, *workspace.scene.track (workspace.selection.track()));
    }

    patternBar.update();
    swing.update();
    toolRow.refit();        // the swing and its amount take more or less room
    canvas.rebuild();
    velocity.repaint();
    resized();
    repaint();
}

void StepsView::paint (juce::Graphics& g)
{
    auto body = getLocalBounds();
    body.removeFromTop (size::toolbar);
    g.fillAll (color::raised);
    g.setColour (color::grouped);

    // The rows cover their own place, which is most of the body.
    if (shownPattern == 0) return g.fillRect (body);
    g.fillRect (body.withLeft (canvas.getRight()));
    g.setColour (color::text2);
    shownUsage = usageText (workspace, shownPattern);
    drawText (g, shownUsage, TextStyle::body, toolRow.freeArea() + toolRow.getPosition(), juce::Justification::centredRight);

    g.setColour (color::grouped);
    g.fillRect (body.withY (canvas.getBottom()).withHeight (laneGap).withLeft (laneHeader.getRight()));
    g.setColour (color::panel);
    g.fillRect (laneHeader.withTop (canvas.getBottom()));
    g.setColour (color::text);
    drawText (g, "Velocity", TextStyle::body, laneHeader.reduced (size::inset, 0).withHeight (26));

    if (const auto* t = workspace.scene.track (laneNotes.track()))
    {
        g.setColour (color::text2);
        drawText (g, t->name, TextStyle::small, laneHeader.reduced (size::inset, 0).withHeight (26).withTrimmedLeft (60), juce::Justification::centredRight);
    }
}

void StepsView::resized()
{
    auto area = getLocalBounds();
    toolRow.setBounds (area.removeFromTop (size::toolbar).reduced (size::inset, 0));
    empty.setBounds (area);

    // Low rows are for when that shows more of them, and high ones for when there is room left.
    int laneSpace = juce::jmin (laneHeight, area.getHeight() / 2);
    layout.rowHeight = StepLayout::usualRow;
    if (canvas.idealHeight() > area.getHeight() - laneSpace - laneGap) layout.rowHeight = StepLayout::lowRow;
    else if (const int numRows = canvas.idealHeight() / StepLayout::usualRow; numRows > 0)
    {
        layout.rowHeight = juce::jmin (StepLayout::highRow, (area.getHeight() - laneSpace - laneGap) / numRows);
        laneSpace = juce::jmin (highestLane, area.getHeight() - laneGap - canvas.idealHeight());
    }

    // If the rows don't all fit, the lane takes what is left below the last whole one.
    if (const int forRows = area.getHeight() - laneSpace - laneGap; forRows > layout.rowHeight && forRows < canvas.idealHeight()) laneSpace += forRows % layout.rowHeight;
    auto lane = area.removeFromBottom (laneSpace);
    laneHeader = lane.removeFromLeft (StepsCanvas::headerWidth);
    velocity.setBounds (lane);
    area.removeFromBottom (laneGap);

    const bool needsBar = canvas.idealHeight() > area.getHeight();
    vertical.setBounds (needsBar ? area.removeFromRight (scrollBarSize) : juce::Rectangle<int>());
    canvas.setBounds (area);
    horizontal.setBounds (area.removeFromBottom (scrollBarSize).withTrimmedLeft (StepsCanvas::headerWidth));
    viewMoved();
}

/** What the view may show, for steps of this length and as many rows as there are. */
void StepsView::updateLimits()
{
    auto& view = canvas.timeline.view;
    const int width = juce::jmax (1, canvas.getWidth() - StepsCanvas::headerWidth);
    const auto step = (double) layout.step;
    view.finest = step / StepLayout::widestZoomed;
    view.coarsest = step / StepLayout::narrowWidth;
    view.maxY = juce::jmax (0, canvas.idealHeight() - canvas.getHeight());
    view.end = ViewMotion::End { (double) layout.length, (double) StepLayout::inset, (double) width };

    if (isFitted)
    {
        const double x = axis.origin / axis.ticksPerPixel;
        layout.fitTo (width);
        axis.ticksPerPixel = step / layout.cellWidth;
        axis.origin = x * axis.ticksPerPixel;
    }

    const int most = juce::jmax (0, layout.totalWidth() - width);
    if (canvas.scrollX() > most) axis.origin = most * axis.ticksPerPixel;
    scrollY = juce::jlimit (0.0, view.maxY, scrollY);
}

void StepsView::viewMoved()
{
    // Only a zoom gives cells another width than the view has worked out for them.
    if (canvas.timeline.view.isZooming() || axis.ticksPerPixel != (double) layout.step / layout.cellWidth)
    {
        if (shownScale > 0.0 && axis.ticksPerPixel != shownScale) isFitted = false;
        layout.cellWidth = StepShape (layout).cellWidth (axis.ticksPerPixel);
    }

    updateLimits();
    shownScale = axis.ticksPerPixel;
    const int shown = juce::jmax (1, canvas.getWidth() - StepsCanvas::headerWidth);
    horizontal.setRangeLimits (0.0, juce::jmax (shown, layout.totalWidth()), juce::dontSendNotification);
    horizontal.setCurrentRange (canvas.scrollX(), shown, juce::dontSendNotification);
    vertical.setRangeLimits (0.0, juce::jmax (canvas.getHeight(), canvas.idealHeight()), juce::dontSendNotification);
    vertical.setCurrentRange (scrollY, canvas.getHeight(), juce::dontSendNotification);
    canvas.repaint();
    velocity.repaint();
}

void StepsView::scrollBarMoved (juce::ScrollBar* bar, double start)
{
    if (bar == &vertical) scrollY = start; else axis.origin = start * axis.ticksPerPixel;
    viewMoved();
}

//==============================================================================
bool StepsView::canPerform (Action a) const
{
    if (a == Action::finerGrid || a == Action::coarserGrid) return true;
    if (a == Action::zoomIn || a == Action::zoomOut || a == Action::zoomToFit) return shownPattern != 0;
    if (a == Action::remove || a == Action::nudgeLeft || a == Action::nudgeRight)
    {
        return ! laneNotes.notes().empty();
    }

    return patternActions.canPerform (a);
}

void StepsView::performAction (Action a)
{
    const int track = laneNotes.track();
    const auto* p = laneNotes.item();

    if (a == Action::finerGrid || a == Action::coarserGrid)
    {
        layout.step = a == Action::finerGrid ? juce::jmax<Ticks> (480, layout.step / 2) : juce::jmin<Ticks> (1920, layout.step * 2);
        update();
    }
    else if (a == Action::zoomIn || a == Action::zoomOut)
    {
        canvas.timeline.zoomAround ((canvas.getWidth() - StepsCanvas::headerWidth) / 2.0, a == Action::zoomIn ? 1.5 : 1.0 / 1.5);
    }
    else if (a == Action::zoomToFit)
    {
        isFitted = true;
        canvas.timeline.view.stop();
        updateLimits();
        viewMoved();
    }
    else if (a == Action::remove && p != nullptr)
    {
        setNotes (workspace, shownPattern, "Clear steps", { { track, {} } });
    }
    else if ((a == Action::nudgeLeft || a == Action::nudgeRight) && p != nullptr)
    {
        setNotes (workspace, shownPattern, "Shift steps", { { track, steps::rotated (laneNotes.notes(), a == Action::nudgeLeft ? -layout.step : layout.step, p->length) } });
    }
    else
    {
        patternActions.perform (a, *this);
    }
}

bool StepsView::stepBack()      { return canvas.cancelDrag(); }
}
