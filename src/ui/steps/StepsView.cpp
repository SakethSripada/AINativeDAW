#include "StepsView.h"
#include "ui/support/Snap.h"
#include "ui/support/TimeText.h"

namespace daw::ui
{
StepsView::StepsView (Workspace& w)
    : workspace (w), patternActions (w), patternBar (w), swing (w), canvas (w, layout, scrollX),
      velocity (w, [this] (Ticks t) { return stemOf (t); })
{
    setTitle ("Steps");
    setOpaque (true);

    for (auto* c : std::initializer_list<juce::Component*> { &patternBar, &lengthChoice, &stepChoice, &swing, &viewport, &velocity, &horizontal }) addAndMakeVisible (c);
    addChildComponent (empty);
    viewport.setViewedComponent (&canvas, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (12);
    horizontal.setAutoHide (true);
    horizontal.addListener (this);
    canvas.onRename = [this] (int track) { if (onRenameTrack) onRenameTrack (track); };

    stepChoice.setItems ({ { 1920, "1/8" }, { 1280, "1/8T" }, { 960, "1/16" }, { 640, "1/16T" }, { 480, "1/32" } });
    stepChoice.onChange = [this] (int ticks) { layout.step = ticks; update(); };
    lengthChoice.onChange = [this] (int ticks) { workspace.setProperty ({ Kind::pattern, workspace.selection.pattern() }, "len", toJuce (notation::printTicks (ticks))); };

    workspace.addListener (this);
    workspace.selection.addListener (this);
    update();
}

StepsView::~StepsView()
{
    workspace.selection.removeListener (this);
    workspace.removeListener (this);
}

/** The stem of a step is in its middle, and those of its repeats in the middle of theirs. */
float StepsView::stemOf (Ticks t) const
{
    const int step = steps::indexOf (t, layout.step);
    int repeats = 1;

    if (const auto* p = workspace.scene.pattern (shownPattern))
        if (const auto lane = p->notes.find (workspace.currentLane()); lane != p->notes.end())
            repeats = juce::jmax (1, (int) std::count_if (lane->second.begin(), lane->second.end(), [&] (auto& n) { return steps::indexOf (n.start, layout.step) == step; }));

    const auto within = (float) (t - step * layout.step) / (float) layout.step + 0.5f / (float) repeats;
    return (float) (layout.xOf (step) - scrollX) + (float) layout.cellWidth * within;
}

void StepsView::sceneChanged (int parts)
{
    if (parts == Scene::clips)
    {
        patternBar.update();
        return repaint (getLocalBounds().removeFromTop (size::toolbar));    // how often it is used
    }

    if (parts == Scene::mixer) return canvas.repaint();
    update();
}

void StepsView::selectionChanged()
{
    if (workspace.selection.pattern() != shownPattern) return update();
    velocity.setChannel (workspace.currentLane());
    velocity.repaint();
    canvas.repaint();
    repaint (laneHeader);
}

void StepsView::update()
{
    const auto* p = workspace.scene.pattern (workspace.selection.pattern());
    shownPattern = p != nullptr ? p->number : 0;
    const bool isOpen = p != nullptr;
    layout.length = isOpen ? p->length : 0;
    layout.bar = workspace.scene.barIn (shownPattern);

    for (auto* c : std::initializer_list<juce::Component*> { &lengthChoice, &stepChoice, &swing, &viewport, &velocity, &horizontal }) c->setVisible (isOpen);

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
        empty.show ("Add a track, then draw its steps here");
    }
    else
    {
        const auto* t = workspace.scene.track (workspace.selection.track());
        empty.show ((t != nullptr ? t->name : juce::String ("This track")) + " has no pattern yet", "New pattern", [this] { patternActions.perform (Action::newPattern, *this); });
    }

    patternBar.update();
    swing.update();
    canvas.rebuild();
    velocity.setChannel (workspace.currentLane());
    velocity.repaint();
    resized();
    repaint();
}

void StepsView::paint (juce::Graphics& g)
{
    auto body = getLocalBounds();
    const auto toolbar = body.removeFromTop (size::toolbar);
    g.fillAll (colour::raised);
    g.setColour (colour::grouped);

    // The rows cover their own place, which is most of the body.
    if (shownPattern == 0) return g.fillRect (body);
    g.fillRect (body.withLeft (viewport.getX() + canvas.getWidth()));
    g.setColour (colour::text2);
    drawText (g, "Length", TextStyle::body, lengthLabel);
    drawText (g, "Step", TextStyle::body, stepLabel);
    drawText (g, usageText (workspace, shownPattern), TextStyle::body, toolbar.withTrimmedRight (size::inset).withLeft (swing.getRight() + 12), juce::Justification::centredRight);

    g.setColour (colour::grouped);
    g.fillRect (toolbar.withY (viewport.getBottom()).withHeight (laneGap).withLeft (laneHeader.getRight()));
    g.setColour (colour::panel);
    g.fillRect (laneHeader.withTop (viewport.getBottom()));
    g.setColour (colour::text);
    drawText (g, "Velocity", TextStyle::body, laneHeader.reduced (size::inset, 0).withHeight (26));

    if (const auto* t = workspace.scene.track (workspace.currentLane()))
    {
        g.setColour (colour::text2);
        drawText (g, t->name, TextStyle::small, laneHeader.reduced (size::inset, 0).withHeight (26).withTrimmedLeft (60), juce::Justification::centredRight);
    }
}

void StepsView::resized()
{
    auto area = getLocalBounds();
    auto bar = area.removeFromTop (size::toolbar).reduced (size::inset, 0).withSizeKeepingCentre (getWidth() - 2 * size::inset, size::controlHeight);
    patternBar.setBounds (bar.removeFromLeft (PatternBar::idealWidth));
    bar.removeFromLeft (size::groupGap);
    lengthLabel = bar.removeFromLeft (42);
    lengthChoice.setBounds (bar.removeFromLeft (70));
    bar.removeFromLeft (size::groupGap);
    stepLabel = bar.removeFromLeft (30);
    stepChoice.setBounds (bar.removeFromLeft (62));
    bar.removeFromLeft (size::groupGap);
    swing.setBounds (bar.removeFromLeft (swing.idealWidth()));
    empty.setBounds (area);

    // If the rows don't all fit, the lane takes what is left below the last whole one.
    int laneSpace = juce::jmin (laneHeight, area.getHeight() / 2);
    if (const int forRows = area.getHeight() - laneSpace - laneGap; forRows > StepLayout::rowHeight && forRows < canvas.idealHeight()) laneSpace += forRows % StepLayout::rowHeight;
    auto lane = area.removeFromBottom (laneSpace);
    laneHeader = lane.removeFromLeft (StepsCanvas::headerWidth);
    velocity.setBounds (lane);
    viewport.setBounds (area.withTrimmedBottom (laneGap));

    layout.fitTo (juce::jmax (1, viewport.getMaximumVisibleWidth() - StepsCanvas::headerWidth));
    const int shown = juce::jmax (1, viewport.getMaximumVisibleWidth() - StepsCanvas::headerWidth);
    scrollX = juce::jlimit (0, juce::jmax (0, layout.totalWidth() - shown), scrollX);
    horizontal.setRangeLimits (0.0, juce::jmax (shown, layout.totalWidth()), juce::dontSendNotification);
    horizontal.setCurrentRange (scrollX, shown, juce::dontSendNotification);
    horizontal.setBounds (area.removeFromBottom (12).withTrimmedLeft (StepsCanvas::headerWidth));
    canvas.setSize (viewport.getMaximumVisibleWidth(), juce::jmax (canvas.idealHeight(), viewport.getHeight()));
    canvas.repaint();
}

void StepsView::scrollBarMoved (juce::ScrollBar*, double start)
{
    scrollX = juce::roundToInt (start);
    canvas.repaint();
    velocity.repaint();
}

void StepsView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const auto across = wheel.deltaX != 0.0f ? wheel.deltaX : e.mods.isShiftDown() ? wheel.deltaY : 0.0f;
    if (across != 0.0f) horizontal.setCurrentRangeStart (horizontal.getCurrentRangeStart() - across * 200.0);
}

//==============================================================================
bool StepsView::canPerform (Action a) const
{
    if (a == Action::finerGrid || a == Action::coarserGrid) return true;
    if (a == Action::remove || a == Action::nudgeLeft || a == Action::nudgeRight)
    {
        const auto* p = workspace.scene.pattern (shownPattern);
        const auto lane = p != nullptr ? p->notes.find (workspace.currentLane()) : notation::ChannelNotes::const_iterator();
        return p != nullptr && lane != p->notes.end() && ! lane->second.empty();
    }

    return patternActions.canPerform (a);
}

void StepsView::performAction (Action a)
{
    const int track = workspace.currentLane();
    const auto* p = workspace.scene.pattern (shownPattern);

    if (a == Action::finerGrid || a == Action::coarserGrid)
    {
        layout.step = a == Action::finerGrid ? juce::jmax<Ticks> (480, layout.step / 2) : juce::jmin<Ticks> (1920, layout.step * 2);
        update();
    }
    else if (a == Action::remove && p != nullptr)
    {
        setNotes (workspace, shownPattern, "Clear steps", { { track, {} } });
    }
    else if ((a == Action::nudgeLeft || a == Action::nudgeRight) && p != nullptr)
    {
        setNotes (workspace, shownPattern, "Shift steps", { { track, steps::rotated (p->notes.at (track), a == Action::nudgeLeft ? -layout.step : layout.step, p->length) } });
    }
    else
    {
        patternActions.perform (a, *this);
    }
}

bool StepsView::stepBack()      { return canvas.cancelDrag() || velocity.cancelDrag(); }
}
