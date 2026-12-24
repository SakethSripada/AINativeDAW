#include "ArrangementView.h"
#include "commands/PatternCommands.h"
#include "commands/Routing.h"
#include "ui/support/Prompt.h"
#include "ui/support/Snap.h"
#include "ui/support/WindowServices.h"

namespace daw::ui
{
namespace
{
constexpr int rulerHeight = 28, scrollBarSize = 14;

std::vector<Segmented::Option> toolOptions()
{
    return { { Icon::pointer, {}, "Pointer", shortcutText (Action::pointerTool) }, { Icon::pencil, {}, "Draw", shortcutText (Action::drawTool) },
             { Icon::scissors, {}, "Slice", shortcutText (Action::sliceTool) }, { Icon::mute, {}, "Mute", shortcutText (Action::muteTool) } };
}
}

ArrangementView::ArrangementView (Workspace& w)
    : workspace (w), actions (w, state), canvas (w, state, layout, laneValues), list (w, state, layout, laneValues, canvas.timeline), sections (w, state, canvas.timeline), songTime (w, state, canvas.timeline),
      ruler (w.scene, canvas.timeline, state.axis), tools ("Tool", toolOptions())
{
    setTitle ("Song");
    setOpaque (true);

    for (auto* c : std::initializer_list<juce::Component*> { &canvas, &list, &sections, &songTime, &ruler, &tools, &snapChoice, &addTrack, &zoomOut, &zoomIn, &vertical, &horizontal })
        addAndMakeVisible (c);

    canvas.timeline.onMoved = [this] { viewMoved(); };
    canvas.onClipMenu = [this] (int clip, Ticks at) { showClipMenu (clip, at); };
    canvas.onTakeMenu = [this] (int clip) { takesMenu (clip).showMenuAsync (juce::PopupMenu::Options().withMousePosition().withStandardItemHeight (24)); };
    list.onLayoutChanged = [this] { layoutChanged(); list.repaint(); };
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
    sections.onDropMoved = [this] (std::optional<Ticks> t) { canvas.setDropLine (t); };
    sections.onSelect = [this] (TimeRange r) { workspace.selection.setRange (r); };
    ruler.onLoopChanged = [this] (TimeRange r)
    {
        workspace.selection.setRange (r);
        workspace.transport.setLoopRange ({ r.start, r.end });
    };

    tools.onChange = [this] (int i) { workspace.setTool ((Tool) i); };
    snapChoice.onChange = [this] (int id) { state.grid = gridOf (id); showGrid(); };
    addTrack.onClick = [this] { performAction (Action::addTrack); };
    zoomIn.onClick = [this] { zoom (1.5); };
    zoomOut.onClick = [this] { zoom (1.0 / 1.5); };
    vertical.addListener (this);
    horizontal.addListener (this);
    vertical.setAutoHide (true);
    horizontal.setAutoHide (true);

    updateGrids();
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
    canvas.repaint();
    repaint (magnetArea);
}

//==============================================================================
void ArrangementView::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    const auto header = getLocalBounds().removeFromTop (size::header);
    g.setColour (color::text);
    drawText (g, "Song", TextStyle::strong, titleArea());
    g.setColour (state.grid == 0 ? color::textOff : color::text2);
    drawIcon (g, Icon::magnet, magnetArea.toFloat(), 14.0f);

    if (hasFocus) drawPill (g, juce::Rectangle<int> (size::inset, header.getBottom() - 5, 14, 2).toFloat(), color::on);         // as in a row of tabs
}

juce::Rectangle<int> ArrangementView::titleArea() const     { return { size::inset, 0, 80, size::header }; }

void ArrangementView::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop (size::header).withSizeKeepingCentre (getWidth(), size::controlHeight);
    header.removeFromLeft (98);
    tools.setBounds (header.removeFromLeft (tools.idealWidth()));
    header.removeFromLeft (size::groupGap);
    magnetArea = header.removeFromLeft (14);
    header.removeFromLeft (size::relatedGap);
    snapChoice.setBounds (header.removeFromLeft (80));
    header.removeFromRight (size::relatedGap);
    zoomIn.setBounds (header.removeFromRight (24));
    zoomOut.setBounds (header.removeFromRight (24));

    auto top = area.removeFromTop (rulersHeight());
    addTrack.setBounds (top.removeFromLeft (size::trackHeader).withSizeKeepingCentre (addTrack.idealWidth(), size::controlHeight).withX (size::inset));
    sections.setBounds (top.removeFromTop (sectionsHeight()));
    songTime.setBounds (top.removeFromTop (top.getHeight() - rulerHeight));
    ruler.setBounds (top);
    list.setBounds (area.removeFromLeft (size::trackHeader));
    canvas.setBounds (area);
    vertical.setBounds (area.removeFromRight (scrollBarSize).reduced (0, size::gap));
    horizontal.setBounds (area.removeFromBottom (scrollBarSize).reduced (size::gap, 0));
    viewMoved();
}

void ArrangementView::layoutChanged()
{
    layout.update (workspace.scene, state);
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
    for (auto* c : std::initializer_list<juce::Component*> { &ruler, &sections, &songTime }) c->repaint();
    canvas.viewMoved();
    list.viewMoved();
}

/** Sections and changes of tempo take no room until there are any. */
int ArrangementView::sectionsHeight() const     { return workspace.scene.sectionList().empty() ? 0 : SectionStrip::height; }
int ArrangementView::rulersHeight() const       { return rulerHeight + sectionsHeight() + (songTime.isNeeded() ? SongTimeStrip::height : 0); }

void ArrangementView::scrollBarMoved (juce::ScrollBar* bar, double start)
{
    auto& view = canvas.timeline.view;
    if (bar == &vertical) view.set (state.axis.origin, state.axis.ticksPerPixel, start); else view.set (start, state.axis.ticksPerPixel, state.scrollY);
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
    if (parts & Scene::song) updateGrids();
    if (parts == Scene::mixer) return list.repaint();
    const double top = state.scrollY;
    if (sections.getHeight() != sectionsHeight() || sections.getHeight() + songTime.getHeight() != rulersHeight() - rulerHeight) resized();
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
    if (parts & (Scene::sections | Scene::song)) sections.repaint();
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
    canvas.timeline.travel (axis, state.scrollY);
}

void ArrangementView::reveal (const Destination& d)
{
    // A track in a folded group has no row until the group is open.
    if (const auto* t = workspace.scene.track (d.track); t != nullptr && layout.rowOf (d.track) == nullptr)
    {
        for (; t != nullptr; t = workspace.scene.track (t->parent)) state.folded.erase (t->parent);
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
    for (const auto* t = workspace.scene.track (channel); t != nullptr; t = workspace.scene.track (t->parent)) state.folded.erase (t->parent);

    state.keepLane (channel, key);
    refresh();

    for (auto& lane : layout.lanes())
        if (lane.key == key) scrollTo (lane.y, lane.bottom());
}

void ArrangementView::toolChanged()             { tools.setSelected ((int) workspace.tool()); }

void ArrangementView::selectionChanged()
{
    canvas.selectionChanged();
    list.repaint();
    sections.repaint();

    if (const auto* row = layout.rowOf (workspace.selection.track()); row != nullptr && ! canvas.isMouseButtonDown() && ! list.isMouseButtonDown())
        scrollTo (row->y, row->bottom());
}

/** As little as is needed to show these heights. */
void ArrangementView::scrollTo (int y, int bottom)
{
    const double wanted = juce::jlimit ((double) juce::jmax (0, bottom - canvas.getHeight()), (double) juce::jmax (0, y, bottom - canvas.getHeight()), state.scrollY);
    if (wanted != state.scrollY) canvas.timeline.travel (canvas.timeline.view.target(), wanted);
}

void ArrangementView::frame (double seconds)
{
    const int x = canvas.frame (seconds);

    const auto loop = workspace.transport.loopRange();
    ruler.setLoop ({ loop.start, loop.end }, workspace.transport.isLooping());
    ruler.setPlayhead (x);
}

//==============================================================================
bool ArrangementView::canPerform (Action a) const
{
    switch (a)
    {
        case Action::zoomIn:
        case Action::zoomOut:
        case Action::zoomToFit:
        case Action::newSection:
        case Action::finerGrid:
        case Action::coarserGrid:       return true;
        case Action::zoomToSelection:   return actions.extent().has_value();
        default:                        return actions.canPerform (a);
    }
}

void ArrangementView::performAction (Action a)
{
    const auto fit = [&] (Ticks start, Ticks end)
    {
        auto axis = state.axis;
        axis.fit (start, end, canvas.getWidth() - 20.0, ArrangementState::finest, ArrangementState::coarsest);
        canvas.timeline.travel (axis, state.scrollY);
    };

    switch (a)
    {
        case Action::zoomIn:            return zoom (1.5);
        case Action::zoomOut:           return zoom (1.0 / 1.5);
        case Action::zoomToFit:         return fit (0, juce::jmax (workspace.scene.length(), workspace.scene.bar() * 8));
        case Action::zoomToSelection:   if (const auto r = actions.extent()) fit (r->start, r->end); return;

        case Action::newSection:        return sections.add (workspace.transport.position());

        case Action::finerGrid:
        case Action::coarserGrid:
            state.grid = steppedGrid (state.step (workspace.scene.bar()), a == Action::finerGrid, workspace.scene.bar() * 4);
            return showGrid();

        case Action::addTrack:          return servicesOf (*this).pick ({ .what = PickerRequest::What::sound, .track = juce::jmax (0, workspace.selection.track()), .from = addTrack.getScreenBounds() });

        default: return actions.perform (a);
    }
}

bool ArrangementView::stepBack()
{
    if (canvas.cancelDrag() || list.cancelDrag()) return true;
    if (workspace.selection.clips().empty() && ! workspace.selection.range()) return false;
    workspace.selection.clear();
    return true;
}

void ArrangementView::askForPatternName (int number)
{
    if (const auto* p = workspace.scene.pattern (number))
        askForText (*this, "Rename pattern", p->name, [this, number] (juce::String name) { workspace.setProperty ({ Kind::pattern, number }, "name", name); });
}

void ArrangementView::showRulerMenu (Ticks at)
{
    juce::PopupMenu menu;
    menu.addItem ("New section here", [this, at] { sections.add (at); });
    menu.addItem ("Change tempo here", [this, at] { songTime.addTempo (at); });
    menu.addItem ("Change time signature here", [this, at] { songTime.addMeter (at); });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (180).withStandardItemHeight (24));
}

juce::PopupMenu ArrangementView::takesMenu (int clip)
{
    juce::PopupMenu menu;
    const auto* item = workspace.scene.clip (clip);

    for (int take = 1; item != nullptr && take <= item->take.count; ++take)
        menu.addItem ("Take " + juce::String (take), true, take == item->take.chosen,
                      [this, clip, take] { workspace.setProperty ({ Kind::clip, clip }, "take", juce::String (take)); });

    return menu;
}

void ArrangementView::showClipMenu (int clip, Ticks at)
{
    const auto* item = workspace.scene.clip (clip);
    if (item == nullptr) return;
    const auto* pattern = workspace.scene.pattern (item->pattern);
    const int number = item->pattern;

    juce::PopupMenu menu;
    const auto add = [&] (juce::String text, juce::String shortcut, Icon icon, std::function<void()> run, bool isEnabled = true)
    {
        juce::PopupMenu::Item row (text);
        row.shortcutKeyDescription = shortcut;
        row.isEnabled = isEnabled;
        if (icon != Icon::none) row.image = iconDrawable (icon, color::text2);
        row.action = std::move (run);
        menu.addItem (std::move (row));
    };

    const auto run = [this] (Action a) { return [this, a] { actions.perform (a); }; };
    const auto cut = workspace.scene.bars().snap (at, state.step (workspace.scene.bar()));
    add ("Slice here", {}, Icon::scissors, [this, cut] { actions.splitAt (cut); }, cut > item->start && cut < item->end());
    add ("Duplicate", shortcutText (Action::duplicate), Icon::copy, run (Action::duplicate));
    const bool isShared = pattern != nullptr && pattern->uses > 1;
    add ("Loop this clip", shortcutText (Action::loopClip), Icon::loop, [this, clip] { workspace.transport.setLoopedClip (clip); });
    if (item->take.count > 1) menu.addSubMenu ("Takes", takesMenu (clip));
    if (! item->audio) add ("Make unique", isShared ? shortcutText (Action::makeUnique) : juce::String ("Used once"), Icon::link, run (Action::makeUnique), isShared);
    menu.addSeparator();
    add (item->mute ? "Unmute" : "Mute", shortcutText (Action::muteSelection), Icon::mute, run (Action::muteSelection));

    if (item->audio)
    {
        const auto toggle = [this, clip] (const char* property, bool isOn) { return [=, this] { workspace.setProperty ({ Kind::clip, clip }, property, isOn ? "off" : "on"); }; };
        add (item->audio->reversed ? "Play forward" : "Play backward", {}, Icon::none, toggle ("reverse", item->audio->reversed));
        add (item->audio->loops ? "Don't loop" : "Loop", {}, Icon::loop, toggle ("loop", item->audio->loops));
        add ("Rename clip", {}, Icon::pencil, [this, clip, name = item->audio->name]
        {
            askForText (*this, "Rename clip", name, [this, clip] (juce::String text) { workspace.setProperty ({ Kind::clip, clip }, "name", text); });
        });
    }
    else add ("Rename pattern", {}, Icon::pencil, [this, number] { askForPatternName (number); });
    add ("Bounce to a new track", {}, Icon::waveform, [this, clip] { workspace.render ("Bounce clip", "clip.bounce(c" + juce::String (clip) + ")"); });
    menu.addSeparator();
    add ("Delete", shortcutText (Action::remove), Icon::bin, run (Action::remove));
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (220).withStandardItemHeight (24));
}
}
