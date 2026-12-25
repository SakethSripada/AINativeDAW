#include "NotesView.h"
#include "ui/notes/NoteValues.h"
#include "ui/support/KeyMenu.h"
#include "ui/support/PointerMenu.h"
#include "ui/support/Snap.h"

namespace daw::ui
{
namespace
{
constexpr int noKeyId = 100;
constexpr auto* noPattern = "Choose a track with a sound first";

std::vector<Segmented::Option> toolOptions()
{
    return { { Icon::pencil, {}, "Draw", shortcutText (Action::drawTool) }, { Icon::brush, {}, "Paint", shortcutText (Action::paintTool) },
             { Icon::pointer, {}, "Pointer", shortcutText (Action::pointerTool) }, { Icon::scissors, {}, "Slice", shortcutText (Action::sliceTool) } };
}
}

NotesView::NotesView (Workspace& w)
    : workspace (w), patternActions (w), noteActions (w, state), patternBar (w, state.shown), tools ("Tool", toolOptions()), swing (w, state.shown), canvas (w, state), ruler (w.scene, canvas.timeline, state.axis),
      keys (w, state, canvas.timeline), velocity (w, state.shown, canvas.timeline, [this] (Ticks t) { return (float) state.axis.toX (t) + 3.0f + (float) laneLead; }), audio (w), recorder (w)
{
    setTitle ("Notes");
    setOpaque (true);

    for (auto* c : std::initializer_list<juce::Component*> { &toolRow, &ruler, &keys, &canvas, &vertical, &horizontal, &velocity, &velocityHeader }) addAndMakeVisible (c);
    addChildComponent (above);
    addChildComponent (below);
    addChildComponent (empty);
    addChildComponent (audio);

    using Side = ToolRow::Side;
    toolRow.add (patternBar, { .group = 0, .importance = 9 });
    toolRow.add (laneChoice, { .group = 1, .importance = 3, .width = 116 });
    toolRow.add (tools,      { .group = 2, .importance = 8 });
    toolRow.add (snapChoice, { .group = 3, .importance = 7 });
    toolRow.add (keyChoice,  { .group = 4, .importance = 5, .width = 92 });
    toolRow.add (fold,       { .group = 4, .importance = 2 });
    toolRow.add (ghosts,     { .group = 4, .importance = 1 });
    toolRow.add (quantize,   { .group = 5, .importance = 4, .side = Side::right });
    toolRow.add (noteTools,  { .group = 5, .importance = 4, .side = Side::right });
    toolRow.add (listen,     { .group = 5, .importance = 2, .side = Side::right });
    toolRow.add (swing,      { .group = 5, .importance = 3, .side = Side::right });
    snapChoice.setIcon (Icon::magnet);
    laneChoice.setTextWhenNone ("Track");
    tools.setReasonWhenDisabled (noPattern);
    snapChoice.setReasonWhenDisabled (noPattern);
    addChildComponent (recorder);

    canvas.timeline.onMoved = [this] { viewMoved(); };
    ruler.grid = [this] { return state.step (state.shown.bar()); };
    ruler.onLocate = [this] (Ticks t) { locate (t); };
    ruler.showsLoop = false;

    laneChoice.onChange = [this] (int track) { workspace.selection.setTrack (track); };
    canvas.onMenu = [this] { showMenu(); };
    canvas.onOpenValues = [this] (const Note& n, juce::Rectangle<int> area) { showNoteValues (workspace, state.shown, n, canvas, area); };
    canvas.onVelocityChanged = [this] { openLane (true); };
    velocity.onOpen = [this] { openLane (true); };
    velocityHeader.onClick = [this] { openLane (! isLaneOpen()); };
    velocityHeader.heightNow = [this] { return isLaneOpen() ? laneHeight : VelocityLane::foldedHeight; };
    velocityHeader.onHeight = [this] (int h) { setLaneHeight (h); };
    for (auto* arrow : { &above, &below })
        arrow->onClick = [this, arrow] { const auto to = placeBeyond (whatToShow(), { state.axis, state.scrollY }, arrow == &above); canvas.timeline.travel (to.axis, to.scrollY); };

    tools.onChange = [this] (int i) { setTool ((NoteTool) i); };
    listen.setClickingTogglesState (true);
    listen.setToggleState (state.playsNotes, juce::dontSendNotification);
    listen.setTooltip ("Hear notes\t\nPlays each note while you write or move it");
    listen.onClick = [this] { state.playsNotes = listen.getToggleState(); };
    snapChoice.onChange = [this] (int id) { state.grid = gridOf (id); showGrid(); };
    keyChoice.onChange = [this] (int id) { workspace.setProperty ({ Kind::song, 0 }, "key", id == noKeyId ? juce::String() : allKeys()[(std::size_t) id - 1].toText()); };
    fold.setTooltip (tooltipFor (Action::foldToScale) + "\nHides the rows outside the key");
    fold.onClick = [this] { performAction (Action::foldToScale); };
    ghosts.setClickingTogglesState (true);
    ghosts.setToggleState (true, juce::dontSendNotification);
    ghosts.setTooltip ("Ghosts\t\nShows what the other tracks play at the same time");
    ghosts.onClick = [this] { state.showsGhosts = ghosts.getToggleState(); canvas.repaint(); };
    quantize.setTooltip (tooltipFor (Action::quantize) + "\nMoves notes to the nearest grid line");
    quantize.onClick = [this] { if (canPerform (Action::quantize)) performAction (Action::quantize); };

    noteTools.setTooltip ("Tools\t\nStrum, flam, chop, chords and more, for the selected notes or all");
    noteTools.setMenu ([this] { return noteActions.toolsMenu(); });
    keyChoice.extendMenu = [this] (juce::PopupMenu& menu) { menu.addSeparator(); addOtherScales (menu, workspace); };

    std::vector<Dropdown::Item> keyItems { { noKeyId, "No key" } };
    for (int i = 0; auto& k : allKeys()) keyItems.push_back ({ ++i, k.name(), {}, i == 1 });
    keyChoice.setItems (std::move (keyItems));
    std::vector<Dropdown::Item> grids { { snapOffId, "Off" }, { adaptiveId, "Adaptive" } };
    for (auto& g : gridChoices (workspace.scene.bar())) if (g.ticks <= workspace.scene.bar()) grids.push_back ({ (int) g.ticks, g.name, {}, grids.size() == 2 });
    snapChoice.setItems (std::move (grids));
    snapChoice.setSelected (gridId (state.grid));

    vertical.addListener (this);
    horizontal.addListener (this);
    vertical.setAutoHide (true);
    horizontal.setAutoHide (true);
    workspace.addListener (this);
    workspace.selection.addListener (this);
    workspace.clock.add (*this);
    update();
}

NotesView::~NotesView()
{
    workspace.clock.remove (*this);
    workspace.selection.removeListener (this);
    workspace.removeListener (this);
}

//==============================================================================
/** The audio clip, or the button that records one, covers the piano roll, which stays as it is underneath. */
void NotesView::updateAudio()
{
    const bool wasAudio = audio.isVisible() || recorder.isVisible(), hasClip = AudioView::clipIn (workspace) != nullptr;
    const bool records = ! hasClip && RecordPanel::trackIn (workspace) != 0;
    if (hasClip != audio.isVisible()) audio.setVisible (hasClip);
    if (records != recorder.isVisible()) recorder.setVisible (records);
    if (onContentChanged && (hasClip || records) != wasAudio) onContentChanged (hasClip || records);
}

void NotesView::update()
{
    updateAudio();
    state.shown.update();
    const int patternBefore = std::exchange (shownPattern, state.shown.pattern()), trackBefore = std::exchange (shownTrack, state.shown.track());

    // The first note makes the clip, and that must not move anything.
    const bool isOther = ! workspace.isSameClip (patternBefore, shownPattern) || shownTrack != trackBefore;
    if (isOther && patternBefore > 0 && ! needsPlace) places[{ patternBefore, trackBefore }] = placeNow();

    const auto* p = state.shown.item();
    const bool isOpen = p != nullptr, wasOpen = canvas.isVisible();
    state.key = MusicalKey::parse (workspace.scene.key());
    keys.readNames();

    for (auto* c : std::initializer_list<juce::Component*> { &ruler, &keys, &canvas, &velocity, &velocityHeader, &vertical, &horizontal })
        c->setVisible (isOpen);
    updateTools();

    if (isOpen)
    {
        std::vector<Dropdown::Item> lanes;
        const auto add = [&] (int channel) { if (const auto* t = workspace.scene.track (channel)) lanes.push_back ({ channel, t->name, t->color }); };
        if (p->channels.size() > 1) for (int channel : p->channels) add (channel);
        else for (auto& t : workspace.scene.trackList()) if (t.number == shownTrack || workspace.viewFor (t.number) == View::notes) add (t.number);
        laneChoice.setItems (std::move (lanes));
        laneChoice.setSelected (shownTrack);
        empty.setVisible (false);
        ruler.end = state.shown.playedTo();
        ruler.ownBars = state.shown.bars();
    }
    else if (const auto* t = workspace.scene.track (workspace.selection.track()))
    {
        showEmpty (empty, workspace, *t);
    }
    else
    {
        empty.show ("No track");
    }

    if (! isOpen) laneChoice.setItems ({});

    int keyId = noKeyId;
    if (state.key)
        for (int i = 0; auto& k : allKeys())
            if (++i; k.toText() == state.key->toText()) keyId = i;
    if (state.key && state.key->otherScale != nullptr) keyId = 0;
    keyChoice.setTextWhenNone (state.key ? state.key->name() : juce::String());
    keyChoice.setSelected (keyId);
    fold.setToggleState (state.isFolded && state.key, juce::dontSendNotification);

    patternBar.update();
    swing.update();
    rebuildRows();

    if (isOther)
    {
        wanted.reset();
        canvas.timeline.cancel();
        canvas.timeline.view.stop();
        const auto seen = places.find ({ shownPattern, shownTrack });
        needsPlace = seen == places.end();
        if (! needsPlace)
        {
            state.axis = seen->second.axis;
            state.scrollY = scrollTo (seen->second);
        }
    }

    toolRow.refit();        // the swing and its amount take more or less room
    if (isOther || isOpen != wasOpen || empty.isVisible())
    {
        resized();
        repaint();
    }

    const std::pair ends (state.shown.length(), state.shown.playedTo());
    if (std::exchange (shownEnds, ends) != ends) { updateLimits(); ruler.repaint(); }
    notesChanged();
}

/** Every tool stays in its place. One that has nothing to work on is dimmed and says why. */
void NotesView::updateTools()
{
    const auto* p = state.shown.item();
    const bool isOpen = p != nullptr, hasNotes = isOpen && ! canvas.notes().empty();
    const auto allow = [&] (auto& tool, bool isUseful, const char* reason)
    {
        tool.setEnabled (isUseful);
        tool.setReasonWhenDisabled (isOpen ? reason : noPattern);
    };

    tools.setEnabled (isOpen);
    snapChoice.setEnabled (isOpen);
    allow (laneChoice, isOpen, noPattern);
    allow (ghosts, canvas.updateGhosts(), "No other track plays notes at this time");
    allow (fold, isOpen && state.key, "Choose a key first");
    allow (quantize, hasNotes, "Write some notes first");
    allow (noteTools, hasNotes, "Write some notes first");
}

void NotesView::notesChanged()
{
    if (const auto width = canvas.notesChanged(); ! width.isEmpty()) velocity.repaint (width.getStart() + laneLead - 8, 0, width.getLength() + 16, velocity.getHeight());
    updateHidden();
    canvas.pointAgain();
}

void NotesView::showGrid()
{
    snapChoice.setSelected (gridId (state.grid));
    canvas.repaint();
}

NotesView::Place NotesView::placeNow() const
{
    const double middle = state.scrollY + canvas.getHeight() / 2.0;
    const int pitch = state.rows.pitchAt ((int) middle);
    return { canvas.timeline.view.target(), pitch, middle - state.rows.yOf (pitch), state.rows.height };
}

double NotesView::scrollTo (const Place& place) const
{
    int pitch = place.pitch;
    while (! state.rows.isShown (pitch) && pitch > 0) --pitch;
    if (! state.rows.isShown (pitch)) pitch = state.rows.pitches().back();
    return state.rows.yOf (pitch) + place.inside * state.rows.height / place.rowHeight - canvas.getHeight() / 2.0;
}

/** Which pitches have a row. The pitch in the middle stays where it is, to the pixel. */
void NotesView::rebuildRows()
{
    rowsAreOld = canvas.timeline.current() != nullptr;
    if (rowsAreOld) return;                     // what is held stays under the pointer
    std::bitset<128> used;
    for (auto& n : canvas.notes()) used.set ((std::size_t) n.pitch);
    auto rows = state.rows;
    rows.rebuild (state.isFolded ? state.key : std::nullopt, used);
    if (rows.pitches() == state.rows.pitches()) return;

    const auto place = placeNow();
    state.rows = rows;
    state.motion.clear();                       // its rows are others now
    state.scrollY = scrollTo (place);
    canvas.repaint();
    viewMoved();
}

void NotesView::setTool (NoteTool t)
{
    state.tool = t;
    tools.setSelected ((int) t);
    canvas.pointAgain();
}

void NotesView::showMenu()
{
    noteActions.menu().showMenuAsync (menuAtPointer().withMinimumWidth (190).withStandardItemHeight (24));
}

//==============================================================================
void NotesView::sceneChanged (int parts)
{
    if (parts == Scene::mixer) return;
    updateAudio();
    if ((parts & ~(Scene::clips | Scene::patterns | Scene::sections)) != 0) canvas.repaint();      // the key or a color, say
    update();
}

void NotesView::selectionChanged()
{
    updateAudio();
    const int clip = state.shown.clip();
    state.shown.update();
    if (state.shown.pattern() != shownPattern || state.shown.track() != shownTrack || state.shown.clip() != clip) return update();
    notesChanged();
}

void NotesView::scrollBarMoved (juce::ScrollBar* bar, double start)
{
    if (bar == &vertical) canvas.timeline.scrollTo (state.axis.origin, start); else canvas.timeline.scrollTo (start, state.scrollY);
    viewMoved();
}

void NotesView::frame (double seconds)
{
    const int x = canvas.frame (seconds);
    ruler.setPlayhead (x >= 0 ? x : -100);
    if (audio.isVisible()) audio.wave.frame (seconds);
    if (rowsAreOld && canvas.timeline.current() == nullptr) rebuildRows();

    if (! laneTop.isMoving()) return laneSteps.rest();
    if (! laneTop.step (laneSteps.next (seconds), 0.5) && std::exchange (laneSpace, juce::roundToInt (laneTop.value())) != laneSpace) placeGrid (false);
    placeLane();
}

void NotesView::locate (Ticks t)
{
    const auto* use = workspace.scene.clip (state.shown.clip());
    if (use == nullptr) return workspace.report ({ "this pattern isn't on the timeline yet, so it can't be played from here" });
    workspace.transport.setPosition (use->start + std::max<Ticks> (0, t - use->offset));
}

//==============================================================================
bool NotesView::canPerform (Action a) const
{
    if (audio.isVisible()) return audio.canPerform (a);
    if (recorder.isVisible()) return false;

    switch (a)
    {
        case Action::zoomIn:
        case Action::zoomOut:
        case Action::zoomToFit:
        case Action::finerGrid:
        case Action::coarserGrid:
        case Action::pointerTool:
        case Action::drawTool:
        case Action::paintTool:
        case Action::sliceTool:     return shownPattern != 0;
        case Action::foldToScale:   return shownPattern != 0 && state.key.has_value();
        case Action::zoomToSelection:   return ! state.shown.selected().empty();
        default:                    return patternActions.canPerform (a) || noteActions.canPerform (a);
    }
}

void NotesView::performAction (Action a)
{
    if (audio.isVisible()) return audio.performAction (a);

    switch (a)
    {
        case Action::zoomIn:
        case Action::zoomOut:
            return canvas.timeline.zoomAround (canvas.getWidth() / 2.0, a == Action::zoomIn ? 1.5 : 1.0 / 1.5);

        case Action::zoomToFit:
        case Action::zoomToSelection:
        {
            const auto show = whatToShow();
            const auto chosen = a == Action::zoomToFit ? show.notes : edits::take (show.notes, state.shown.selected()).chosen;
            auto time = wholeOf (show);
            if (a == Action::zoomToSelection && ! chosen.empty())
            {
                time = { chosen.front().start, 0 };
                for (auto& n : chosen) time.end = std::max (time.end, n.start + n.length);
                time.end = std::max (time.end, time.start + notation::ticksPerBeat);        // or one short note would fill the view
            }
            const auto place = placeToFit (show, time, chosen);
            return canvas.timeline.travel (place.axis, place.scrollY);
        }

        case Action::finerGrid:
        case Action::coarserGrid:
            state.grid = steppedGrid (state.step (state.shown.bar()), a == Action::finerGrid, state.shown.bar());
            return showGrid();

        case Action::drawTool:      return setTool (NoteTool::draw);
        case Action::paintTool:     return setTool (NoteTool::paint);
        case Action::pointerTool:   return setTool (NoteTool::pointer);
        case Action::sliceTool:     return setTool (NoteTool::slice);

        case Action::foldToScale:
            state.isFolded = ! state.isFolded;
            fold.setToggleState (state.isFolded, juce::dontSendNotification);
            rebuildRows();
            return viewMoved();

        default:
            if (patternActions.canPerform (a)) return patternActions.perform (a, *this);
            return noteActions.perform (a);
    }
}

bool NotesView::stepBack()
{
    if (audio.isVisible()) return audio.stepBack();
    if (canvas.cancelDrag()) return true;
    if (state.shown.selected().empty()) return false;
    workspace.selection.setNotes ({});
    return true;
}
}
