#include "NotesView.h"
#include "ui/support/KeyMenu.h"
#include "ui/support/Snap.h"

namespace daw::ui
{
namespace
{
constexpr int noKeyId = 100;

std::vector<Segmented::Option> toolOptions()
{
    return { { Icon::pointer, {}, "Pointer", shortcutText (Action::pointerTool) }, { Icon::pencil, {}, "Draw", shortcutText (Action::drawTool) },
             { Icon::scissors, {}, "Slice", shortcutText (Action::sliceTool) }, { Icon::mute, {}, "Mute", shortcutText (Action::muteTool) } };
}
}

NotesView::NotesView (Workspace& w)
    : workspace (w), patternActions (w), noteActions (w, state), patternBar (w), tools ("Tool", toolOptions()), swing (w), canvas (w, state), ruler (w.scene, canvas.timeline, state.axis),
      keys (w, state, canvas.timeline), velocity (w, canvas.timeline, [this] (Ticks t) { return (float) state.axis.toX (t) + 3.0f + (float) laneLead; }), audio (w)
{
    setTitle ("Notes");
    setOpaque (true);

    for (auto* c : std::initializer_list<juce::Component*> { &patternBar, &laneChoice, &tools, &snapChoice, &keyChoice, &fold, &ghosts, &swing, &noteTools, &quantize,
                                                            &ruler, &keys, &canvas, &velocity, &vertical, &horizontal })
        addAndMakeVisible (c);
    addChildComponent (empty);
    addChildComponent (audio);

    canvas.timeline.onMoved = [this] { viewMoved(); };
    ruler.grid = [this] { return state.step (canvas.bar()); };
    ruler.onLocate = [this] (Ticks t) { locate (t); };
    ruler.showsLoop = false;

    laneChoice.onChange = [this] (int track) { workspace.selection.setTrack (track); };
    tools.onChange = [this] (int i) { workspace.setTool ((Tool) i); };
    snapChoice.onChange = [this] (int id) { state.grid = gridOf (id); showGrid(); };
    keyChoice.onChange = [this] (int id) { workspace.setProperty ({ Kind::song, 0 }, "key", id == noKeyId ? juce::String() : allKeys()[(std::size_t) id - 1].toText()); };
    fold.setTooltip (tooltipFor (Action::foldToScale) + "\nHides the rows outside the key");
    fold.onClick = [this] { performAction (Action::foldToScale); };
    ghosts.setClickingTogglesState (true);
    ghosts.setToggleState (true, juce::dontSendNotification);
    ghosts.setTooltip ("Ghosts\t\nOutlines the notes of the pattern's other tracks");
    ghosts.onClick = [this] { state.showsGhosts = ghosts.getToggleState(); canvas.repaint(); };
    quantize.setTooltip (tooltipFor (Action::quantize) + "\nMoves notes to the nearest grid line");
    quantize.onClick = [this] { if (canPerform (Action::quantize)) performAction (Action::quantize); };

    noteTools.setTooltip ("Tools\t\nStrum, flam, chop, chords and more, for the selected notes or all");
    noteTools.onClick = [this] { noteActions.toolsMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&noteTools).withMinimumWidth (170).withStandardItemHeight (24)); };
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
/** The audio clip covers the piano roll, which stays as it is underneath. */
void NotesView::updateAudio()
{
    const bool isAudio = AudioView::clipIn (workspace) != nullptr;
    if (isAudio == audio.isVisible()) return;
    audio.setVisible (isAudio);
    if (onContentChanged) onContentChanged (isAudio);
}

void NotesView::update()
{
    updateAudio();
    const auto* p = pattern();
    const bool isOpen = p != nullptr;
    const int number = isOpen ? p->number : 0;
    const bool isOtherPattern = number != shownPattern, isOther = isOtherPattern || workspace.currentLane() != shownChannel;
    if (isOther && shownPattern > 0 && ! needsFit) places[{ shownPattern, shownChannel }] = placeNow();
    const bool hadLanes = laneChoice.isVisible(), wasOpen = canvas.isVisible();
    shownPattern = number;
    shownChannel = state.channel = workspace.currentLane();
    state.key = MusicalKey::parse (workspace.scene.key());

    for (auto* c : std::initializer_list<juce::Component*> { &laneChoice, &tools, &snapChoice, &keyChoice, &fold, &ghosts, &swing, &noteTools, &quantize, &ruler, &keys, &canvas, &velocity, &vertical, &horizontal })
        c->setVisible (isOpen);
    laneChoice.setVisible (isOpen && p->channels.size() > 1);
    ghosts.setVisible (isOpen && p->channels.size() > 1);

    if (isOpen)
    {
        std::vector<Dropdown::Item> lanes;
        for (int channel : p->channels) if (const auto* t = workspace.scene.track (channel)) lanes.push_back ({ channel, t->name, t->color });
        laneChoice.setItems (std::move (lanes));
        laneChoice.setSelected (state.channel);
        empty.setVisible (false);
        ruler.end = p->length;
        ruler.ownBars = workspace.scene.barsIn (p->number);
    }
    else if (const auto* t = workspace.scene.track (workspace.selection.track()))
    {
        empty.show (t->name + " has no pattern yet", "New pattern", [this] { patternActions.perform (Action::newPattern, *this); });
    }
    else
    {
        empty.show ("Add a track, then write its notes here");
    }

    int keyId = noKeyId;
    if (state.key)
        for (int i = 0; auto& k : allKeys())
            if (++i; k.toText() == state.key->toText()) keyId = i;
    if (state.key && state.key->otherScale != nullptr) keyId = 0;
    keyChoice.setTextWhenNone (state.key ? state.key->name() : juce::String());
    keyChoice.setSelected (keyId);
    fold.setEnabled (state.key.has_value());
    fold.setReasonWhenDisabled ("Choose a key first");
    fold.setToggleState (state.isFolded && state.key, juce::dontSendNotification);

    patternBar.update();
    swing.update();
    noteTools.setEnabled (isOpen && ! canvas.notes().empty());
    velocity.setChannel (state.channel);
    rebuildRows();

    if (isOther)
    {
        canvas.timeline.cancel();
        canvas.timeline.view.stop();
        if (const auto seen = places.find ({ shownPattern, shownChannel }); seen != places.end())
        {
            state.axis = seen->second.axis;
            state.scrollY = scrollTo (seen->second);
            needsFit = false;
        }
        else needsFit = true;
    }

    if (isOther || laneChoice.isVisible() != hadLanes || isOpen != wasOpen || empty.isVisible())
    {
        resized();
        repaint();
    }

    const auto length = isOpen ? p->length : 0;
    if (std::exchange (shownLength, length) != length) { updateLimits(); ruler.repaint(); }
    notesChanged();
}

void NotesView::notesChanged()
{
    if (const auto width = canvas.notesChanged(); ! width.isEmpty()) velocity.repaint (width.getStart() + laneLead - 8, 0, width.getLength() + 16, velocity.getHeight());
}

void NotesView::showGrid()
{
    snapChoice.setSelected (gridId (state.grid));
    canvas.repaint();
    repaint (magnetArea);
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
    std::vector<int> used;
    for (auto& n : canvas.notes()) used.push_back (n.pitch);
    auto rows = state.rows;
    rows.rebuild (state.isFolded ? state.key : std::nullopt, used);
    if (rows.pitches() == state.rows.pitches()) return;

    const auto place = placeNow();
    state.rows = rows;
    state.scrollY = scrollTo (place);
    canvas.repaint();
    viewMoved();
}

NotesView::Place NotesView::wholePattern() const
{
    const auto* p = pattern();
    if (p == nullptr) return placeNow();
    Place place { state.axis };
    place.axis.fit (0, juce::jmax (p->length, canvas.bar()), canvas.getWidth() - 40.0, NotesState::finest, NotesState::coarsest);

    // Centered on the notes, or on the pitch the track's sound starts from.
    int low = 60, high = 60;
    if (const auto* t = workspace.scene.track (state.channel)) low = high = t->root;
    const auto& list = canvas.notes();
    if (! list.empty()) low = 127, high = 0;
    for (auto& n : list) { low = juce::jmin (low, n.pitch); high = juce::jmax (high, n.pitch); }
    place.pitch = juce::jlimit (0, 127, (low + high) / 2);
    return place;
}

void NotesView::updateLimits()
{
    canvas.timeline.view.maxY = juce::jmax (0, state.rows.totalHeight() - canvas.getHeight());
    state.scrollY = juce::jlimit (0.0, canvas.timeline.view.maxY, state.scrollY);
    vertical.setRangeLimits (0.0, state.rows.totalHeight(), juce::dontSendNotification);
    vertical.setCurrentRange (state.scrollY, canvas.getHeight(), juce::dontSendNotification);
    const auto* p = pattern();
    const double shown = canvas.getWidth() * state.axis.ticksPerPixel;
    horizontal.setRangeLimits (0.0, juce::jmax ((double) (p != nullptr ? p->length : 0) + 40.0 * state.axis.ticksPerPixel, state.axis.origin + shown), juce::dontSendNotification);
    horizontal.setCurrentRange (state.axis.origin, shown, juce::dontSendNotification);
}

void NotesView::viewMoved()
{
    updateLimits();
    for (auto* c : std::initializer_list<juce::Component*> { &keys, &ruler, &velocity }) c->repaint();
    canvas.viewMoved();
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

    const auto lane = area.removeFromBottom (laneHeight).withWidth (keysWidth);
    g.setColour (color::panel);
    g.fillRect (lane);
    g.setColour (color::text);
    drawText (g, "Velocity", TextStyle::body, lane.withHeight (26).withTrimmedLeft (size::inset));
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
    swing.setBounds (bar.removeFromRight (swing.idealWidth()));

    auto top = area.removeFromTop (rulerHeight);
    ruler.setBounds (top.withTrimmedLeft (keysWidth));
    velocity.setBounds (area.removeFromBottom (laneHeight).withTrimmedLeft (keysWidth - laneLead));
    keys.setBounds (area.removeFromLeft (keysWidth));

    // What was in the middle stays there when the view grows or shrinks.
    state.scrollY += (canvas.getHeight() - area.getHeight()) / 2.0;
    canvas.setBounds (area);
    vertical.setBounds (area.removeFromRight (12));
    horizontal.setBounds (area.removeFromBottom (12));

    if (needsFit && pattern() != nullptr && canvas.getWidth() >= 50)
    {
        needsFit = false;
        const auto place = wholePattern();
        state.axis = place.axis;
        state.scrollY = scrollTo (place);
    }

    viewMoved();
}

//==============================================================================
void NotesView::sceneChanged (int parts)
{
    if (parts == Scene::mixer) return;
    updateAudio();
    if (parts == Scene::clips) return patternBar.update();
    if ((parts & ~(Scene::clips | Scene::patterns | Scene::sections)) != 0) canvas.repaint();      // the key or a color, say
    update();
}

void NotesView::toolChanged()           { tools.setSelected ((int) workspace.tool()); }

void NotesView::selectionChanged()
{
    updateAudio();
    if (workspace.selection.pattern() != shownPattern || workspace.currentLane() != shownChannel) return update();
    notesChanged();
}

void NotesView::scrollBarMoved (juce::ScrollBar* bar, double start)
{
    auto& view = canvas.timeline.view;
    if (bar == &vertical) canvas.timeline.scrollTo (state.axis.origin, start); else canvas.timeline.scrollTo (start, state.scrollY);
    viewMoved();
}

void NotesView::frame (double seconds)
{
    const int x = canvas.frame (seconds);
    ruler.setPlayhead (x >= 0 ? x : -100);
    if (audio.isVisible()) audio.wave.frame (seconds);
}

void NotesView::locate (Ticks t)
{
    const ClipItem* use = nullptr;
    for (auto& c : workspace.scene.clipList())
        if (c.pattern == shownPattern && (use == nullptr || workspace.selection.hasClip (c.number))) use = &c;

    if (use == nullptr) return workspace.report ({ "this pattern isn't on the timeline yet, so it can't be played from here" });
    workspace.transport.setPosition (use->start + std::max<Ticks> (0, t - use->offset));
}

//==============================================================================
bool NotesView::canPerform (Action a) const
{
    if (audio.isVisible()) return false;

    switch (a)
    {
        case Action::zoomIn:
        case Action::zoomOut:
        case Action::zoomToFit:
        case Action::zoomToSelection:
        case Action::finerGrid:
        case Action::coarserGrid:   return shownPattern != 0;
        case Action::foldToScale:   return shownPattern != 0 && state.key.has_value();
        default:                    return patternActions.canPerform (a) || noteActions.canPerform (a);
    }
}

void NotesView::performAction (Action a)
{
    switch (a)
    {
        case Action::zoomIn:
        case Action::zoomOut:
            return canvas.timeline.zoomAround (canvas.getWidth() / 2.0, a == Action::zoomIn ? 1.5 : 1.0 / 1.5);

        case Action::zoomToFit:
        case Action::zoomToSelection:
        {
            const auto place = wholePattern();
            return canvas.timeline.travel (place.axis, scrollTo (place));
        }

        case Action::finerGrid:
        case Action::coarserGrid:
            state.grid = steppedGrid (state.step (canvas.bar()), a == Action::finerGrid, canvas.bar());
            return showGrid();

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
    if (canvas.cancelDrag()) return true;
    if (canvas.selected().empty()) return false;
    workspace.selection.setNotes ({});
    return true;
}
}
