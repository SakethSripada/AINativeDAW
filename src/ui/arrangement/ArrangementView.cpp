#include "ArrangementView.h"
#include "commands/PatternCommands.h"
#include "commands/Routing.h"
#include "model/SongView.h"
#include "ui/support/PointerMenu.h"
#include "ui/support/Snap.h"
#include "ui/support/TrackActions.h"
#include "ui/support/WindowServices.h"

namespace daw::ui
{
namespace
{
constexpr int rulerHeight = 28, scrollBarSize = 14, titleWidth = 48;
}

ArrangementView::ArrangementView (Workspace& w)
    : workspace (w), actions (w, state), canvas (w, state, layout, laneValues), list (w, state, layout, laneValues, canvas.timeline), sections (w, state, canvas.timeline), songTime (w, state, canvas.timeline),
      ruler (w.scene, canvas.timeline, state.axis)
{
    const auto kept = songview::read (w.session.project());
    state.grid = kept.grid;
    state.cutsBelow = kept.cutsBelow;
    state.movesAutomation = kept.movesAutomation;
    state.folded = kept.folded;

    setTitle ("Song");
    setOpaque (true);

    for (auto* c : std::initializer_list<juce::Component*> { &canvas, &list, &sections, &songTime, &ruler, &toolRow, &addTrack, &soloOff, &vertical, &horizontal })
        addAndMakeVisible (c);

    toolRow.add (tools,      { .group = 0, .importance = 3 });
    toolRow.add (snap,       { .group = 1, .importance = 2 });
    toolRow.add (snapChoice, { .group = 1, .importance = 2 });
    toolRow.add (write,      { .group = 2, .importance = 1 });
    toolRow.add (zoomIn,     { .group = 3, .importance = 1, .side = ToolRow::Side::right });
    toolRow.add (zoomOut,    { .group = 3, .importance = 1, .side = ToolRow::Side::right });

    canvas.timeline.onMoved = [this] { viewMoved(); };
    canvas.onClipMenu = [this] (int clip, Ticks at) { showClipMenu (clip, at); };
    canvas.onTakeMenu = [this] (int clip) { takesMenu (clip).showMenuAsync (menuAtPointer().withStandardItemHeight (24)); };
    canvas.onOpenClip = [this] (int clip, Ticks at) { actions.openEditor (clip, at); };
    list.onLayoutChanged = [this] { layoutChanged(); list.repaint(); rememberView(); };
    list.onRowsMoved = [this] { rowsMoved(); };
    list.onToggleAutomation = [this] (int channel) { toggleAutomation (channel); };
    ruler.grid = [this] { return state.step (workspace.scene.bar()); };

    ruler.onLocate = [this] (Ticks t) { workspace.transport.setPosition (t); };
    ruler.rememberLoop = [this]
    {
        return [this, loop = workspace.transport.loopSettings(), range = workspace.selection.range()]
        {
            workspace.transport.setLoopSettings (loop);
            workspace.selection.setRange (range);
        };
    };
    ruler.onWholeSong = [this] { workspace.transport.setLoopMode (LoopMode::song); };
    ruler.onMenu = [this] (Ticks t) { showRulerMenu (t); };
    sections.onReveal = [this] (TimeRange r) { reveal (r); };
    actions.onReveal = [this] (TimeRange r) { reveal (r); };
    sections.onSelect = [this] (TimeRange r) { workspace.selection.setClips ({}); workspace.selection.setRange (r); };
    ruler.onLoopChanged = [this] (TimeRange r)
    {
        workspace.selection.setRange (r);
        workspace.transport.setLoopRange ({ r.start, r.end });
    };

    tools.onChange = [this] (Tool t) { workspace.setTool (t); };
    snapChoice.onChange = [this] (int id) { setGrid (gridOf (id)); };
    snap.setTooltip (tooltipFor (Action::toggleSnap));
    snap.onClick = [this] { performAction (Action::toggleSnap); };
    snapChoice.extendMenu = [this] (juce::PopupMenu& menu) { addClipChoices (menu); };
    write.setOnColor (color::record);
    write.setTooltip (tooltipFor (Action::writeAutomation));
    write.onClick = [this] { performAction (Action::writeAutomation); };
    soloOff.setOnColor (color::solo);
    soloOff.setReasonWhenDisabled ("No track is soloed");
    soloOff.onClick = [this] { trackactions::unsoloAll (workspace); };
    addTrack.setToggleState (true, juce::dontSendNotification);         // the next thing to do in a new song, so it is the bright one
    addTrack.onClick = [this] { performAction (Action::addTrack); };
    zoomIn.onClick = [this] { zoom (1.5); };
    zoomOut.onClick = [this] { zoom (1.0 / 1.5); };
    vertical.addListener (this);
    horizontal.addListener (this);
    vertical.setAutoHide (true);
    horizontal.setAutoHide (true);

    updateGrids();
    showGrid();
    showSolo();
    workspace.addListener (this);
    workspace.selection.addListener (this);
    workspace.clock.add (*this);
    layoutChanged();
}

ArrangementView::~ArrangementView()
{
    workspace.clock.remove (*this);
    workspace.selection.removeListener (this);
    workspace.removeListener (this);
}

void ArrangementView::updateGrids()
{
    std::vector<Dropdown::Item> items { { snapOffId, "Off" }, { adaptiveId, "Adaptive" } };
    for (auto& g : gridChoices (workspace.scene.bar())) items.push_back ({ (int) g.ticks, g.name, {}, items.size() == 2 });
    snapChoice.setItems (std::move (items));
    snapChoice.setSelected (gridId (state.grid));
}

void ArrangementView::showGrid()
{
    snapChoice.setSelected (gridId (state.grid));
    snap.setToggleState (state.grid != 0, juce::dontSendNotification);
    canvas.repaint();
}

void ArrangementView::setGrid (Ticks grid)
{
    if (grid == 0 && state.grid != 0) gridBeforeOff = state.grid;
    state.grid = grid;
    showGrid();
    rememberView();
}

/** So that the project opens the way it was left. */
void ArrangementView::rememberView()    { songview::write (workspace.session.project(), { state.grid, state.cutsBelow, state.movesAutomation, state.folded }); }

//==============================================================================
void ArrangementView::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    const auto header = getLocalBounds().removeFromTop (size::header);
    g.setColour (color::text);
    drawText (g, "Song", TextStyle::strong, titleArea());

    if (hasFocus) drawPill (g, juce::Rectangle<int> (size::inset, header.getBottom() - 5, 14, 2).toFloat(), color::on);         // as in a row of tabs
}

juce::Rectangle<int> ArrangementView::titleArea() const     { return { size::inset, 0, titleWidth, size::header }; }

void ArrangementView::resized()
{
    auto area = getLocalBounds();
    toolRow.setBounds (area.removeFromTop (size::header).withTrimmedLeft (size::inset + titleWidth).withTrimmedRight (size::relatedGap));

    auto top = area.removeFromTop (rulersHeight());
    auto corner = top.removeFromLeft (size::trackHeader).reduced (size::inset, 0);
    corner = corner.withSizeKeepingCentre (corner.getWidth(), size::primaryHeight);
    addTrack.setBounds (corner.removeFromLeft (addTrack.idealWidth()));
    soloOff.setBounds (corner.removeFromRight (soloOff.idealWidth()));
    sections.setBounds (top.removeFromTop (SectionStrip::height));
    songTime.setBounds (top.removeFromTop (top.getHeight() - rulerHeight));
    ruler.setBounds (top);
    list.setBounds (area.removeFromLeft (size::trackHeader));
    canvas.setBounds (area);
    vertical.setBounds (area.removeFromRight (scrollBarSize).reduced (0, size::gap));
    horizontal.setBounds (area.removeFromBottom (scrollBarSize).reduced (size::gap, 0));
    viewMoved();
}

void ArrangementView::nameTrack (int track)
{
    const auto* row = layout.rowOf (track);
    if (row != nullptr && row->y >= state.top() && row->y + 20 <= state.top() + list.getHeight()) list.rename (track);
}

void ArrangementView::layoutChanged()
{
    const auto before = layout.settledRows();
    for (auto& [channel, keys] : state.openLanes) std::erase_if (keys, [this] (auto& key) { return ! workspace.session.project().exists (key.ref); });

    // Every lane keeps its place, whether it gets its first point or loses its last.
    for (auto& item : workspace.scene.automationList()) if (state.openLanes.count (item.channel) > 0) state.keepLane (item.channel, item.key);
    layout.update (workspace.scene, state);
    if (layout.settledRows() != before) list.repaint();
    laneValues.update (workspace.session.project(), layout.lanes());
    updateLimits();
    canvas.clipsChanged();
}

void ArrangementView::updateLimits()
{
    canvas.timeline.view.maxY = juce::jmax (0, layout.totalHeight() + 40 - canvas.getHeight());
    state.scrollY = juce::jlimit (0.0, canvas.timeline.view.maxY, state.scrollY);
    vertical.setRangeLimits (0.0, layout.totalHeight() + 40.0, juce::dontSendNotification);
    vertical.setCurrentRange (state.scrollY, canvas.getHeight(), juce::dontSendNotification);

    const auto shown = (double) canvas.getWidth() * state.axis.ticksPerPixel;
    const auto songEnd = (double) (workspace.scene.length() + workspace.scene.bar() * 16);
    horizontal.setRangeLimits (0.0, juce::jmax (songEnd, state.axis.origin + shown), juce::dontSendNotification);
    horizontal.setCurrentRange (state.axis.origin, shown, juce::dontSendNotification);
}

void ArrangementView::viewMoved()
{
    updateLimits();
    sections.refresh();
    for (auto* c : std::initializer_list<juce::Component*> { &ruler, &songTime }) c->repaint();
    canvas.viewMoved();
    list.viewMoved();
}

/** Changes of tempo take no room until there are any. */
int ArrangementView::rulersHeight() const       { return rulerHeight + SectionStrip::height + (songTime.isNeeded() ? SongTimeStrip::height : 0); }

void ArrangementView::scrollBarMoved (juce::ScrollBar* bar, double start)
{
    if (bar == &vertical) canvas.timeline.scrollTo (state.axis.origin, start); else canvas.timeline.scrollTo (start, state.scrollY);
    viewMoved();
}

void ArrangementView::zoom (double factor)
{
    // Around the playhead when it is in view, because that is where the work is.
    const double playhead = state.axis.toX (workspace.transport.position());
    const bool isInView = playhead >= 0 && playhead < canvas.getWidth();
    canvas.timeline.zoomAround (isInView ? playhead : canvas.getWidth() / 2.0, factor);
}

//==============================================================================
void ArrangementView::sceneChanged (int parts)
{
    showSolo();
    if (parts & Scene::song) updateGrids();
    if (parts == Scene::mixer) return list.repaint();
    const double top = state.scrollY;
    if (sections.getHeight() + songTime.getHeight() != rulersHeight() - rulerHeight) resized();
    layoutChanged();

    if (parts == Scene::automation)
    {
        canvas.repaintLanes();
        return list.repaint();
    }

    // Moving clips and writing notes touch only the clips. Anything else may show anywhere.
    if ((parts & ~(Scene::clips | Scene::patterns | Scene::sections)) != 0 || state.scrollY != top)
    {
        canvas.repaint();
        viewMoved();
        list.repaint();
    }
    if (parts & (Scene::sections | Scene::song | Scene::clips)) sections.refresh();      // the last one ends with the last clip
}

void ArrangementView::showSolo()
{
    const bool isAny = trackactions::isAnySoloed (workspace.scene);
    soloOff.setVisible (isAny);
    soloOff.setToggleState (isAny, juce::dontSendNotification);
}

void ArrangementView::marksChanged()
{
    ruler.setProposed (workspace.marks().range);
    canvas.repaint();
}

void ArrangementView::reveal (TimeRange range)
{
    auto axis = canvas.timeline.view.target();
    const auto shown = (Ticks) (canvas.getWidth() * axis.ticksPerPixel);
    if ((double) range.start >= axis.origin && (double) range.end <= axis.origin + (double) shown) return;
    if (range.end - range.start > shown) axis.fit (range.start, range.end, canvas.getWidth() - 20.0, ArrangementState::finest, ArrangementState::coarsest);
    else                                 axis.origin = juce::jmax (0.0, (double) range.start - 24.0 * axis.ticksPerPixel);
    canvas.timeline.travel (axis, canvas.timeline.view.targetY());
}

void ArrangementView::reveal (const Destination& d)
{
    // A track in a folded group has no row until the group is open.
    if (const auto* t = workspace.scene.track (d.track); t != nullptr && layout.rowOf (d.track) == nullptr)
    {
        for (; t != nullptr; t = workspace.scene.track (t->parent)) if (t->parent != 0) state.folded[t->parent] = false;
        refresh();
    }

    if (const auto* row = layout.rowOf (d.track)) scrollTo (row->y, row->bottom());
    if (d.range) reveal (*d.range);
}

void ArrangementView::toggleAutomation (int channel)
{
    if (state.openLanes.erase (channel) > 0) return refresh();

    // Something to draw on for a track without any: its level is what is automated most.
    if (! workspace.scene.isAutomated (channel)) return showAutomation ({ channelRef (channel), "vol" });
    state.openLanes[channel];
    refresh();
}

void ArrangementView::showAutomation (const AutomationKey& key)
{
    const auto& project = workspace.session.project();
    if (! project.exists (key.ref)) return;
    const auto owner = key.ref.kind == Kind::device ? commands::channelOf (project, *project.device (key.ref.number)) : key.ref;
    const int channel = owner.kind == Kind::master ? masterChannel : owner.number;
    for (const auto* t = workspace.scene.track (channel); t != nullptr; t = workspace.scene.track (t->parent)) if (t->parent != 0) state.folded[t->parent] = false;

    state.keepLane (channel, key);
    refresh();
    rememberView();

    for (auto& lane : layout.lanes())
        if (lane.key == key) scrollTo (lane.y, lane.bottom());
}

void ArrangementView::toolChanged()             
{
    tools.setSelected (workspace.tool());
    write.setToggleState (workspace.writesAutomation(), juce::dontSendNotification);
    canvas.toolChanged();
}

void ArrangementView::selectionChanged()
{
    if (! workspace.selection.clips().empty()) canvas.laneEditor().clearSelection();
    canvas.selectionChanged();
    list.repaint();
    sections.repaint();

    if (const auto* row = layout.rowShowing (workspace.selection.track()); row != nullptr && ! canvas.isMouseButtonDown() && ! list.isMouseButtonDown())
        scrollTo (row->y, row->bottom());
}

void ArrangementView::rowsMoved()
{
    laneValues.update (workspace.session.project(), layout.lanes());
    canvas.clipsChanged();
    list.repaint();
}

/** As little as is needed to show these heights. */
void ArrangementView::scrollTo (int y, int bottom)
{
    const double now = canvas.timeline.view.targetY();
    const double wanted = juce::jlimit ((double) juce::jmax (0, bottom - canvas.getHeight()), (double) juce::jmax (0, y, bottom - canvas.getHeight()), now);
    if (wanted != now) canvas.timeline.travel (canvas.timeline.view.target(), wanted);
}

void ArrangementView::frame (double seconds)
{
    if (! layout.isMoving()) rowSteps.rest();
    else if (layout.step (rowSteps.next (seconds))) rowsMoved();

    const int x = canvas.frame (seconds);

    const auto loop = workspace.transport.loopRange();
    ruler.setLoop ({ loop.start, loop.end }, workspace.transport.isLooping());
    ruler.setPlayhead (x);
}

//==============================================================================
/** What the keys do to selected points of a lane, which are only there while no clip is selected. */
bool ArrangementView::performOnPoints (Action a)
{
    auto& lanes = canvas.laneEditor();
    const auto step = juce::jmax<Ticks> (state.step (workspace.scene.bar()), notation::ticksPerBeat / 4);
    constexpr float up = 0.02f;

    switch (a)
    {
        case Action::remove:        lanes.deleteSelected(); return true;
        case Action::copy:          lanes.copySelected(); return true;
        case Action::nudgeLeft:     lanes.moveSelected (-step, 0.0f); return true;
        case Action::nudgeRight:    lanes.moveSelected (step, 0.0f); return true;
        case Action::nudgeUp:       lanes.moveSelected (0, up); return true;
        case Action::nudgeDown:     lanes.moveSelected (0, -up); return true;
        case Action::selectNone:    lanes.clearSelection(); return true;
        default:                    return false;
    }
}

bool ArrangementView::canPerform (Action a) const
{
    if (canvas.laneEditor().hasSelection())
        for (auto wanted : { Action::remove, Action::copy, Action::nudgeLeft, Action::nudgeRight, Action::nudgeUp, Action::nudgeDown, Action::selectNone }) if (a == wanted) return true;

    switch (a)
    {
        case Action::zoomIn:
        case Action::zoomOut:
        case Action::zoomToFit:
        case Action::newSection:
        case Action::finerGrid:
        case Action::coarserGrid:
        case Action::writeAutomation:
        case Action::toggleSnap:        return true;
        case Action::showTouched:       return workspace.lastTouched() != nullptr;
        case Action::zoomToSelection:   return actions.extent().has_value();
        case Action::remove:            return sections.chosen() != nullptr || actions.canPerform (a);
        default:                        return actions.canPerform (a);
    }
}

void ArrangementView::performAction (Action a)
{
    if (canvas.laneEditor().hasSelection() && performOnPoints (a)) return;

    const auto fit = [&] (Ticks start, Ticks end)
    {
        auto axis = state.axis;
        axis.fit (start, end, canvas.getWidth() - 20.0, ArrangementState::finest, ArrangementState::coarsest);
        canvas.timeline.travel (axis, canvas.timeline.view.targetY());
    };

    switch (a)
    {
        case Action::zoomIn:            return zoom (1.5);
        case Action::zoomOut:           return zoom (1.0 / 1.5);
        case Action::zoomToFit:         return fit (0, juce::jmax (workspace.scene.length(), workspace.scene.bar() * 8));
        case Action::zoomToSelection:   if (const auto r = actions.extent()) fit (r->start, r->end); return;

        case Action::remove:            return sections.chosen() != nullptr ? sections.deleteChosen() : actions.perform (a);
        case Action::newSection:        return sections.add (workspace.transport.position());

        case Action::finerGrid:
        case Action::coarserGrid:
            return setGrid (steppedGrid (state.step (workspace.scene.bar()), a == Action::finerGrid, workspace.scene.bar() * 4));

        case Action::toggleSnap:        return setGrid (state.grid == 0 ? gridBeforeOff : 0);

        case Action::writeAutomation:   return workspace.setWritesAutomation (! workspace.writesAutomation());
        case Action::showTouched:       if (const auto* key = workspace.lastTouched()) showAutomation (*key); return;

        case Action::addTrack:          return servicesOf (*this).pick ({ .what = PickerRequest::What::sound, .track = juce::jmax (0, workspace.selection.track()), .from = addTrack.getScreenBounds() });

        default: return actions.perform (a);
    }
}

bool ArrangementView::stepBack()
{
    if (canvas.cancelDrag()) return true;       // or one in the track list, which has the same timeline
    if (canvas.laneEditor().clearSelection()) return true;
    if (workspace.selection.clips().empty() && ! workspace.selection.range()) return false;
    workspace.selection.clear();
    return true;
}
}
