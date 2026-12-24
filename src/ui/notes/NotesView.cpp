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
    : workspace (w), patternActions (w), noteActions (w, state), patternBar (w), tools ("Tool", toolOptions()), swing (w), ruler (w.scene, state.axis),
      keys (w, state), canvas (w, state), velocity (w, [this] (Ticks t) { return (float) state.axis.toX (t) + 3.0f + (float) laneLead; }), audio (w)
{
    setTitle ("Notes");
    setOpaque (true);

    for (auto* c : std::initializer_list<juce::Component*> { &patternBar, &laneChoice, &tools, &snapChoice, &keyChoice, &fold, &ghosts, &swing, &noteTools, &quantise,
                                                            &ruler, &keys, &canvas, &velocity, &vertical, &horizontal })
        addAndMakeVisible (c);
    addChildComponent (empty);
    addChildComponent (audio);

    canvas.onViewMoved = [this] { viewMoved(); };
    ruler.onWheel = [this] (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) { canvas.mouseWheelMove (e.getEventRelativeTo (&canvas), wheel); };
    ruler.onLocate = [this] (Ticks t) { locate (t); };
    ruler.showsLoop = false;

    laneChoice.onChange = [this] (int track) { workspace.selection.setTrack (track); };
    tools.onChange = [this] (int i) { workspace.setTool ((Tool) i); };
    snapChoice.onChange = [this] (int id) { state.grid = id == snapOffId ? 0 : id; ruler.grid = state.grid; canvas.repaint(); };
    keyChoice.onChange = [this] (int id) { workspace.setProperty ({ Kind::song, 0 }, "key", id == noKeyId ? juce::String() : allKeys()[(std::size_t) id - 1].toText()); };
    fold.setTooltip (tooltipFor (Action::foldToScale) + "\nHides the rows outside the key");
    fold.onClick = [this] { performAction (Action::foldToScale); };
    ghosts.setClickingTogglesState (true);
    ghosts.setToggleState (true, juce::dontSendNotification);
    ghosts.setTooltip ("Ghosts\t\nOutlines the notes of the pattern's other tracks");
    ghosts.onClick = [this] { state.showsGhosts = ghosts.getToggleState(); canvas.repaint(); };
    quantise.setTooltip (tooltipFor (Action::quantise) + "\nMoves notes to the nearest grid line");
    quantise.onClick = [this] { if (canPerform (Action::quantise)) performAction (Action::quantise); };

    noteTools.setTooltip ("Tools\t\nStrum, flam, chop, chords and more, for the selected notes or all");
    noteTools.onClick = [this] { noteActions.toolsMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&noteTools).withMinimumWidth (170).withStandardItemHeight (24)); };
    keyChoice.extendMenu = [this] (juce::PopupMenu& menu) { menu.addSeparator(); addOtherScales (menu, workspace); };

    std::vector<Dropdown::Item> keyItems { { noKeyId, "No key" } };
    for (int i = 0; auto& k : allKeys()) keyItems.push_back ({ ++i, k.name(), {}, i == 1 });
    keyChoice.setItems (std::move (keyItems));
    std::vector<Dropdown::Item> grids { { snapOffId, "Off" } };
    for (auto& g : gridChoices (workspace.scene.bar())) if (g.ticks <= workspace.scene.bar()) grids.push_back ({ (int) g.ticks, g.name, {}, grids.size() == 1 });
    snapChoice.setItems (std::move (grids));
    snapChoice.setSelected ((int) state.grid);
    ruler.grid = state.grid;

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
    const bool isOther = (isOpen ? p->number : 0) != shownPattern || workspace.currentLane() != shownChannel;
    shownPattern = isOpen ? p->number : 0;
    shownChannel = state.channel = workspace.currentLane();
    state.key = MusicalKey::parse (workspace.scene.key());

    for (auto* c : std::initializer_list<juce::Component*> { &laneChoice, &tools, &snapChoice, &keyChoice, &fold, &ghosts, &swing, &noteTools, &quantise, &ruler, &keys, &canvas, &velocity, &vertical, &horizontal })
        c->setVisible (isOpen);
    laneChoice.setVisible (isOpen && p->channels.size() > 1);
    ghosts.setVisible (isOpen && p->channels.size() > 1);

    if (isOpen)
    {
        std::vector<Dropdown::Item> lanes;
        for (int channel : p->channels) if (const auto* t = workspace.scene.track (channel)) lanes.push_back ({ channel, t->name, t->colour });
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
    velocity.repaint();
    rebuildRows();
    if (isOther) needsFit = true;
    resized();
}

void NotesView::rebuildRows()
{
    std::vector<int> used;
    for (auto& n : canvas.notes()) used.push_back (n.pitch);
    const int middle = state.rows.pitchAt (state.scrollY + canvas.getHeight() / 2);
    state.rows.rebuild (state.isFolded ? state.key : std::nullopt, used);
    if (state.rows.isShown (middle)) state.scrollY = state.rows.yOf (middle) - canvas.getHeight() / 2;
}

void NotesView::showWholePattern()
{
    const auto* p = pattern();
    if (p == nullptr || canvas.getWidth() < 50) return;
    needsFit = false;
    state.axis.fit (0, juce::jmax (p->length, workspace.scene.barIn (workspace.selection.pattern())), canvas.getWidth() - 40.0, NotesState::finest, NotesState::coarsest);

    // Centred on the notes, or on the pitch the track's sound starts from.
    int low = 60, high = 60;
    if (const auto* t = workspace.scene.track (state.channel)) low = high = t->root;
    const auto& list = canvas.notes();
    if (! list.empty()) low = 127, high = 0;
    for (auto& n : list) { low = juce::jmin (low, n.pitch); high = juce::jmax (high, n.pitch); }
    const int middle = juce::jlimit (0, 127, (low + high) / 2);
    int shown = middle;
    while (! state.rows.isShown (shown) && shown > 0) --shown;
    state.scrollY = state.rows.yOf (shown) + state.rows.height / 2 - canvas.getHeight() / 2;
}

void NotesView::viewMoved()
{
    state.scrollY = juce::jlimit (0, juce::jmax (0, state.rows.totalHeight() - canvas.getHeight()), state.scrollY);
    vertical.setRangeLimits (0.0, state.rows.totalHeight(), juce::dontSendNotification);
    vertical.setCurrentRange (state.scrollY, canvas.getHeight(), juce::dontSendNotification);
    const auto* p = pattern();
    const double shown = canvas.getWidth() * state.axis.ticksPerPixel;
    horizontal.setRangeLimits (0.0, juce::jmax ((double) (p != nullptr ? p->length : 0) + 40.0 * state.axis.ticksPerPixel, state.axis.origin + shown), juce::dontSendNotification);
    horizontal.setCurrentRange (state.axis.origin, shown, juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*> { &canvas, &keys, &ruler, &velocity }) c->repaint();
}

//==============================================================================
void NotesView::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().withTrimmedTop (size::toolbar);
    g.fillAll (colour::raised);

    if (shownPattern == 0)
    {
        g.setColour (colour::grouped);
        g.fillRect (area);
        return;
    }

    g.setColour (colour::recess);
    g.fillRect (area.removeFromTop (rulerHeight).withWidth (keysWidth));
    g.setColour (state.grid == 0 ? colour::textOff : colour::text2);
    drawIcon (g, Icon::magnet, magnetArea.toFloat(), 14.0f);

    const auto lane = area.removeFromBottom (laneHeight).withWidth (keysWidth);
    g.setColour (colour::panel);
    g.fillRect (lane);
    g.setColour (colour::text);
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
    snapChoice.setBounds (bar.removeFromLeft (64));
    bar.removeFromLeft (size::groupGap);
    keyChoice.setBounds (bar.removeFromLeft (86));
    bar.removeFromLeft (size::relatedGap);
    fold.setBounds (bar.removeFromLeft (fold.idealWidth()));
    bar.removeFromLeft (size::relatedGap);
    if (ghosts.isVisible()) ghosts.setBounds (bar.removeFromLeft (ghosts.idealWidth()));
    quantise.setBounds (bar.removeFromRight (quantise.idealWidth()));
    bar.removeFromRight (size::relatedGap);
    noteTools.setBounds (bar.removeFromRight (noteTools.idealWidth()));
    bar.removeFromRight (size::relatedGap);
    swing.setBounds (bar.removeFromRight (swing.idealWidth()));

    auto top = area.removeFromTop (rulerHeight);
    ruler.setBounds (top.withTrimmedLeft (keysWidth));
    velocity.setBounds (area.removeFromBottom (laneHeight).withTrimmedLeft (keysWidth - laneLead));
    keys.setBounds (area.removeFromLeft (keysWidth));

    // What was in the middle stays there when the view grows or shrinks.
    state.scrollY += (canvas.getHeight() - area.getHeight()) / 2;
    canvas.setBounds (area);
    vertical.setBounds (area.removeFromRight (12));
    horizontal.setBounds (area.removeFromBottom (12));
    if (needsFit) showWholePattern();
    viewMoved();
    repaint();
}

//==============================================================================
void NotesView::sceneChanged (int parts)
{
    if (parts == Scene::mixer) return;
    updateAudio();
    if (parts == Scene::clips) return patternBar.update();
    update();
}

void NotesView::toolChanged()           { tools.setSelected ((int) workspace.tool()); }

void NotesView::selectionChanged()
{
    updateAudio();
    if (workspace.selection.pattern() != shownPattern || workspace.currentLane() != shownChannel) return update();
    canvas.repaint();
    velocity.repaint();
}

void NotesView::scrollBarMoved (juce::ScrollBar* bar, double start)
{
    if (bar == &vertical) state.scrollY = juce::roundToInt (start); else state.axis.origin = start;
    viewMoved();
}

void NotesView::frame (double)
{
    if (! isShowing()) return;
    const auto position = workspace.positionInPattern (shownPattern);
    ruler.setPlayhead (position ? juce::roundToInt (state.axis.toX (*position)) : -100);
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
            state.axis.zoomAround (canvas.getWidth() / 2.0, a == Action::zoomIn ? 1.5 : 1.0 / 1.5, NotesState::finest, NotesState::coarsest);
            return viewMoved();

        case Action::zoomToFit:
        case Action::zoomToSelection:
            showWholePattern();
            return viewMoved();

        case Action::finerGrid:
        case Action::coarserGrid:
            state.grid = juce::jlimit (notation::ticksPerBeat / 8, workspace.scene.barIn (workspace.selection.pattern()), a == Action::finerGrid ? state.grid / 2 : state.grid * 2);
            snapChoice.setSelected ((int) state.grid);
            ruler.grid = state.grid;
            return canvas.repaint();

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
    if (canvas.cancelDrag() || velocity.cancelDrag()) return true;
    if (workspace.selection.notes().empty()) return false;
    workspace.selection.setNotes ({});
    return true;
}
}
