#include "LayoutHost.h"
#include "ui/support/WindowServices.h"

namespace daw::ui
{
LayoutHost::LayoutHost (Views& v, FrameClock& c) : views (v), clock (c)
{
    setOpaque (true);
    addChildComponent (guide);
    views.addListener (this);
    clock.add (*this);
}

LayoutHost::~LayoutHost()
{
    clock.remove (*this);
    views.removeListener (this);
}

void LayoutHost::resized()
{
    guide.setBounds (getLocalBounds());
    views.setArea (getLocalBounds());
}

ViewGroup* LayoutHost::groupOf (View v) const
{
    for (auto& g : groups) if (g->isVisible() && g->holds (v)) return g.get();
    return nullptr;
}

std::vector<juce::Component*> LayoutHost::edges() const
{
    std::vector<juce::Component*> list;
    for (auto& b : bars) if (b->isVisible()) list.push_back (b.get());
    return list;
}

//==============================================================================
/** The one that shows the view already, so that it moves there; else one that shares a view; else any that is free. */
ViewGroup& LayoutHost::groupFor (const layout::Placed& placed, const layout::Node& node, const std::vector<ViewGroup*>& taken)
{
    const auto isFree = [&] (auto& g) { return std::find (taken.begin(), taken.end(), g.get()) == taken.end(); };
    for (auto& g : groups) if (isFree (g) && g->isVisible() && g->front() == placed.front) return *g;
    for (auto& g : groups) if (isFree (g) && g->isVisible() && std::any_of (node.views.begin(), node.views.end(), [&] (View v) { return g->holds (v); })) return *g;
    for (auto& g : groups) if (isFree (g) && ! g->isVisible()) return *g;

    groups.push_back (std::make_unique<ViewGroup> (views, ViewGroup::Host
    {
        [this] (View v)
        {
            if (const auto* g = views.layout().group (v)) covered = g->front();
            views.open (v);
            if (onChosen) onChosen (v);
        },
        [this] (View v, bool wholeGroup, const juce::MouseEvent& e) { dragTo (v, wholeGroup, e.getEventRelativeTo (this).getPosition()); },
        [this] { drop(); }
    }));
    addChildComponent (*groups.back());
    return *groups.back();
}

void LayoutHost::apply (bool shouldGlide)
{
    const auto& solved = views.solved();

    for (int i = 0; i < numViews; ++i)
        if (auto* pane = views.pane ((View) i); pane != nullptr && ! views.isInFront ((View) i)) pane->setVisible (false);

    std::vector<ViewGroup*> taken;
    std::size_t next = 0;
    layout::visitGroups (views.root(), [&] (const layout::Node& node)
    {
        const auto& placed = solved.groups[next++];
        auto& group = groupFor (placed, node, taken);
        taken.push_back (&group);
        group.show (node, placed);
        group.place (placed.area, shouldGlide);
        group.setVisible (true);
        group.setPaneHasFocus (! placed.isFolded && placed.front == focused);
    });
    for (auto& g : groups) if (std::find (taken.begin(), taken.end(), g.get()) == taken.end()) g->setVisible (false);

    // One that is being dragged stays with its edge, although others come and go.
    const auto isSame = [] (const layout::Edge& a, const layout::Edge& b) { return a.path == b.path && a.index == b.index; };
    std::vector<bool> isUsed (bars.size());
    for (auto& e : solved.edges)
    {
        std::size_t at = 0;
        while (at < bars.size() && (isUsed[at] || ! bars[at]->isHeld || ! isSame (bars[at]->edge, e))) ++at;
        if (at == bars.size()) for (at = 0; at < bars.size() && (isUsed[at] || bars[at]->isHeld);) ++at;
        if (at == bars.size())
        {
            bars.push_back (std::make_unique<EdgeBar> (*this));
            addChildComponent (*bars.back());
            isUsed.push_back (false);
        }
        isUsed[at] = true;
        bars[at]->show (e);
    }
    for (std::size_t i = 0; i < bars.size(); ++i) bars[i]->setVisible (isUsed[i]);
}

/** The layout may also change under a drag, by an agent's proposal or another size of the window. */
void LayoutHost::viewsChanged (bool shouldGlide)
{
    apply (shouldGlide);
    if (! drag) return;
    if (views.isOpen (drag->view)) return findTarget();
    endDrag();
    isCalledOff = true;
}

void LayoutHost::viewTitleChanged (View v)      { if (auto* g = groupOf (v)) g->updateTitles(); }

void LayoutHost::setFocused (View v)
{
    focused = v;
    for (auto& g : groups) if (g->isVisible()) g->setPaneHasFocus (g->front() == v && views.isInFront (v));
}

void LayoutHost::frame (double seconds)
{
    const double since = steps.next (seconds);
    for (std::size_t i = 0; i < bars.size(); ++i) bars[i]->apply();         // which may make another
    for (auto& g : groups) if (g->isVisible()) g->step (since);
}

//==============================================================================
void LayoutHost::begin (View v, bool wholeGroup, juce::Point<int> p)
{
    drag = Drag { v, wholeGroup, views.layout(), p, {} };
    guide.picture = pictureOf (v);
    guide.name = views.title (v);
    if (views.isMaximized()) views.change ([] (auto& l) { l.maximized.reset(); });
    guide.toFront (false);
    guide.setVisible (true);
    if (onDragStarted) onDragStarted();
}

void LayoutHost::dragTo (View v, bool wholeGroup, juce::Point<int> p)
{
    if (isCalledOff) return;
    if (! drag) begin (v, wholeGroup, p);
    drag->pointer = p;
    findTarget();
}

void LayoutHost::findTarget()
{
    const auto p = drag->pointer;

    // With the sizes that are seen, as the drop itself will find them.
    auto l = views.layout();
    layout::settle (l, views.area());
    drag->target = layout::dropTargetAt (l, drag->view, drag->wholeGroup, views.area(), p,
                                         [this] (View front, int x) { auto* g = groupOf (front); return g != nullptr ? g->tabs().insertionAt (x) : -1; });

    const auto* t = dropTarget();
    guide.show (t != nullptr ? t->preview : juce::Rectangle<int>(), t != nullptr ? juce::String (t->words) : juce::String(), p);
    servicesOf (*this).hint (t != nullptr ? juce::String (t->words) : newWindowAt (p) ? juce::String ("Open in its own window") : juce::String(), false);

    const auto* tab = t != nullptr && t->place.kind == layout::Place::Kind::tab ? groupOf (*t->place.anchor) : nullptr;
    for (auto& g : groups) g->tabs().setInsertion (g.get() != tab ? -1 : t->place.index >= 0 ? t->place.index : g->tabs().size());
}

std::optional<juce::Rectangle<int>> LayoutHost::newWindowAt (juce::Point<int> p) const
{
    constexpr int margin = 24;                          // near its border the hand has only slipped
    const auto* group = drag ? groupOf (drag->view) : nullptr;
    if (group == nullptr || getTopLevelComponent()->getScreenBounds().expanded (margin).contains (localPointToGlobal (p))) return {};
    if ((drag->wholeGroup && views.layout().group (drag->view)->views.size() > 1) || ! views.canDetach (drag->view)) return {};

    const auto before = views.windowBounds (drag->view);
    const auto size = before.isEmpty() ? group->getLocalBounds().withHeight (group->getHeight() + size::hintBar) : before;
    return size.withPosition (localPointToGlobal (p) - juce::Point<int> (60, 14));
}

void LayoutHost::drop()
{
    if (std::exchange (isCalledOff, false) || ! drag) return;
    const auto done = *drag;
    const auto outside = done.target ? std::nullopt : newWindowAt (done.pointer);
    endDrag();
    if (outside) views.detach (done.view, *outside);
    else if (done.target)
        views.change ([&] (layout::Layout& l)
        {
            // The press brought the tab to the front. Now that it leaves, what it covered is seen again.
            const auto* from = l.group (done.view);
            const bool isUncovered = ! done.wholeGroup && covered != done.view && from->contains (covered);
            l.move (done.view, done.target->place, done.wholeGroup);
            layout::ask (l, done.view, views.area());
            if (auto* g = l.group (covered); isUncovered && ! g->contains (done.view)) g->current = (int) (std::find (g->views.begin(), g->views.end(), covered) - g->views.begin());
        });
    else if (done.before.maximized)     views.change ([&] (auto& l) { l = done.before; });
    if (onChosen) onChosen (done.view);
}

bool LayoutHost::isBusy() const      { return drag || std::any_of (bars.begin(), bars.end(), [] (auto& b) { return b->isHeld; }); }

bool LayoutHost::cancelDrag()
{
    if (! drag) return std::any_of (bars.begin(), bars.end(), [] (auto& b) { return b->cancel(); });
    const auto left = *drag;
    endDrag();
    isCalledOff = true;
    if (left.before.maximized) views.change ([&] (auto& l) { l = left.before; });
    if (onChosen) onChosen (left.view);
    return true;
}

void LayoutHost::endDrag()
{
    drag.reset();
    guide.setVisible (false);
    guide.picture = {};
    for (auto& g : groups) g->tabs().setInsertion (-1);
    servicesOf (*this).hint ({}, false);
}

juce::Image LayoutHost::pictureOf (View v) const
{
    constexpr float widest = 220.0f, highest = 140.0f;
    auto& pane = *views.pane (v);
    if (pane.getLocalBounds().isEmpty()) return {};
    return pane.createComponentSnapshot (pane.getLocalBounds(), true, juce::jmin (1.0f, widest / (float) pane.getWidth(), highest / (float) pane.getHeight()));
}

//==============================================================================
juce::Rectangle<int> LayoutHost::Guide::pictureArea() const
{
    const int width = juce::jmax (picture.getWidth(), juce::roundToInt (textWidth (name, TextStyle::strong)) + 20);
    return juce::Rectangle<int> (pointer.x + 14, pointer.y + 10, width, size::header + picture.getHeight()).constrainedWithin (getLocalBounds());
}

void LayoutHost::Guide::show (juce::Rectangle<int> next, const juce::String& text, juce::Point<int> p)
{
    repaint (pictureArea());
    if (next != place || text != words) repaint();
    place = next;
    words = text;
    pointer = p;
    repaint (pictureArea());
}

void LayoutHost::Guide::paint (juce::Graphics& g)
{
    if (! place.isEmpty())
    {
        fillRounded (g, place.toFloat(), color::on.withAlpha (0.16f), size::radiusSheet);
        drawSolidRing (g, place.toFloat(), size::radiusSheet, color::on);

        const auto label = place.withSizeKeepingCentre (juce::roundToInt (textWidth (words, TextStyle::strong)) + 24, 28);
        if (place.contains (label))
        {
            drawFloating (g, label.toFloat());
            g.setColour (color::text);
            drawText (g, words, TextStyle::strong, label, juce::Justification::centred);
        }
    }

    auto area = pictureArea();
    if (! g.clipRegionIntersects (area)) return;
    g.beginTransparencyLayer (0.88f);
    g.setColour (color::raised);
    g.fillRect (area);
    g.setColour (color::text);
    drawText (g, name, TextStyle::strong, area.removeFromTop (size::header).withTrimmedLeft (10));
    g.drawImageAt (picture, area.getX(), area.getY());
    g.setColour (color::outlineHover);
    g.drawRect (pictureArea());
    g.endTransparencyLayer();
}

//==============================================================================
void LayoutHost::EdgeBar::show (const layout::Edge& e)
{
    edge = e;
    setTitle (edge.isUpright ? "Width of the views" : "Height of the views");
    setMouseCursor (edge.isUpright ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::UpDownResizeCursor);
    setBounds (edge.area);
}

void LayoutHost::EdgeBar::paint (juce::Graphics& g)
{
    g.fillAll (color::ground);
    if (! isMouseOverOrDragging()) return;
    const auto handle = getLocalBounds().withSizeKeepingCentre (edge.isUpright ? 3 : 40, edge.isUpright ? 40 : 3);
    drawPill (g, handle.toFloat(), isMouseButtonDown() ? color::on : color::outlineHover);
}

void LayoutHost::EdgeBar::mouseDown (const juce::MouseEvent&)
{
    before = latest = host.views.layout();
    isHeld = true;
    repaint();
}

void LayoutHost::EdgeBar::mouseDrag (const juce::MouseEvent& e)
{
    pulledTo = edge.isUpright ? e.getDistanceFromDragStartX() : e.getDistanceFromDragStartY();
}

/** At most once for each frame, however often the mouse reports. */
void LayoutHost::EdgeBar::apply()
{
    if (! pulledTo) return;
    const int by = *std::exchange (pulledTo, {});
    if (host.views.layout() != latest) isHeld = false;      // changed from elsewhere, which going on would undo
    if (! isHeld) return;
    host.views.change ([&] (layout::Layout& l) { l = before; layout::moveEdge (l, host.views.area(), edge, by); }, false);
    latest = host.views.layout();
}

bool LayoutHost::EdgeBar::cancel()
{
    if (! std::exchange (isHeld, false)) return false;
    pulledTo.reset();
    host.views.change ([this] (layout::Layout& l) { l = before; }, false);
    return true;
}

void LayoutHost::EdgeBar::mouseUp (const juce::MouseEvent&)
{
    apply();
    isHeld = false;
    repaint();
}

void LayoutHost::EdgeBar::mouseDoubleClick (const juce::MouseEvent&)
{
    host.views.change ([this] (layout::Layout& l) { layout::resetEdge (l, host.views.area(), edge); });
}

Hint LayoutHost::EdgeBar::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    return { getTitle(), { { "Drag", "Change" }, { "Double click", "Usual size" } } };
}
}
