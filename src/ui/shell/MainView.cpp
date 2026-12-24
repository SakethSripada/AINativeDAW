#include "MainView.h"
#include "engine/EngineHost.h"
#include "ui/devices/plugins/PluginWindow.h"
#include "ui/support/Prompt.h"

namespace daw::ui
{
MainView::MainView (commands::Session& session, Transport& transport, Host h)
    : workspace (session, transport, clock), host (std::move (h)), transportBar (workspace, [this] (Action a) { perform (a); }), arrangement (workspace)
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    setTitle ("Main window");
    tooltips.setOpaque (false);         // its corners are round

    for (auto* c : std::initializer_list<juce::Component*> { &menuBar, &transportBar, &arrangement, &splitter, &dock, &hints }) addAndMakeVisible (c);
    for (auto* bar : { &deviceBar, &questionBar })
    {
        addChildComponent (bar);
        bar->onVisibilityChanged = [this] { resized(); };
    }

    auto steps = std::make_unique<StepsView> (workspace);
    steps->onRenameTrack = [this] (int track) { renameTrack (track); };
    dock.setEditor (Editor::steps, std::move (steps));
    auto notes = std::make_unique<NotesView> (workspace);
    notes->onContentChanged = [this] (bool isAudio) { dock.setLabel (Editor::notes, isAudio ? "Audio" : "Notes"); };
    dock.setEditor (Editor::notes, std::move (notes));

    auto mixer = std::make_unique<MixerView> (workspace);
    mixer->onRenameTrack = [this] (int track) { renameTrack (track); };
    dock.setEditor (Editor::mixer, std::move (mixer));
    dock.setEditor (Editor::devices, std::make_unique<DevicesView> (workspace));
    dock.onStateChanged = [this] { dockChanged(); };

    workspace.onProblem = [this] (juce::String text) { hints.say (text); };
    workspace.onDone = [this] (juce::String text) { hints.say (text, false); };
    workspace.onGo = [this] (const Destination& d, bool toFront) { go (d, toFront); };
    workspace.onShowAutomation = [this] (AutomationKey key) { arrangement.showAutomation (key); };
    hints.onStatusClicked = [this] { perform (Action::settings); };

    if (host.proposals != nullptr)
    {
        review = std::make_unique<Review> (workspace, *host.proposals);
        panel = std::make_unique<ReviewPanel> (*review, clock, [this] (Action a) { perform (a); });
        addChildComponent (*panel);
        revisionSeen = session.revision();
        review->addListener (this);
        reviewChanged();
    }

    if (host.browser) addBrowser();
    addAndMakeVisible (corners);
    addAndMakeVisible (dropGuide);
    dropGuide.onHint = [this] (const juce::String& text) { hints.say (text, false); };

    addChildComponent (playTip);
    workspace.hints.setLearned (host.learnedHints);
    workspace.hints.onLearned = [this] { if (host.hintsLearned) host.hintsLearned (workspace.hints.learned()); };
    workspace.hints.addListener (this);

    commands.registerAllCommandsForTarget (this);
    commands.setFirstCommandTarget (this);
    addKeyListener (commands.getKeyMappings());
    addKeyListener (&typing);                           // the last one is asked first
    menuBar.setModel (&menus);

    setPluginWindowFactory (session.project().edit().engine, [this] (te::Plugin& plugin)
    {
        auto window = PluginWindow::create (plugin);
        if (window != nullptr) window->addKeyListener (commands.getKeyMappings());      // Space still plays
        return window;
    });

    addMouseListener (&focusWatcher, true);
    clock.add (*this);
    focus (&arrangement);
    setSize (1600, 1000);
}

MainView::~MainView()
{
    workspace.hints.removeListener (this);
    if (review != nullptr) review->removeListener (this);
    auto& edit = workspace.session.project().edit();
    for (auto* window : te::PluginWindowState::getAllWindows (edit)) window->closeWindowExplicitly();
    setPluginWindowFactory (edit.engine, {});
    clock.remove (*this);
    removeMouseListener (&focusWatcher);
    removeKeyListener (&typing);
    removeKeyListener (commands.getKeyMappings());
    menuBar.setModel (nullptr);
    commands.setFirstCommandTarget (nullptr);
}

void MainView::resized()
{
    auto area = getLocalBounds();
    corners.setBounds (area);
    dropGuide.setBounds (area);
    menuBar.setBounds (area.removeFromTop (size::menuBar).withTrimmedLeft (size::gap));
    transportBar.setBounds (area.removeFromTop (size::transport));
    hints.setBounds (area.removeFromBottom (size::hintBar));
    area.reduce (size::gutter, 0);

    for (auto* bar : { &deviceBar, &questionBar })
    {
        if (! bar->isVisible()) continue;
        bar->setBounds (area.removeFromTop (size::noticeBar));
        area.removeFromTop (size::gutter);
    }

    if (panel != nullptr && panel->isVisible())
    {
        panel->setBounds (area.removeFromRight (ReviewPanel::width));
        area.removeFromRight (size::gutter);
    }

    if (browserView != nullptr)
    {
        browserView->setVisible (isBrowserShown());
        browserEdge.setVisible (isBrowserShown());
        transportBar.setBrowserOpen (isBrowserShown());

        if (isBrowserShown())
        {
            browserView->setBounds (area.removeFromLeft (host.browser->state.width));
            browserEdge.setBounds (area.removeFromLeft (size::gutter));
        }
    }

    const bool isMaximized = dock.isMaximizedNow(), isOpen = dock.isOpenNow();
    const int height = isMaximized ? area.getHeight() : isOpen ? juce::jlimit (Dock::smallest, juce::jmax (Dock::smallest, area.getHeight() - 160), dockHeight) : Dock::tabHeight;
    dock.setBounds (area.removeFromBottom (height));
    arrangement.setVisible (! isMaximized);
    splitter.setVisible (isOpen && ! isMaximized);
    if (! isMaximized)
    {
        splitter.setBounds (area.removeFromBottom (size::gutter));
        arrangement.setBounds (area);
    }
}

void MainView::setDockHeight (int height)
{
    dockHeight = juce::jlimit (Dock::smallest, juce::jmax (Dock::smallest, getHeight() - 300), height);
    resized();
}

//==============================================================================
void MainView::focus (Pane* pane)
{
    if (pane == nullptr) pane = &arrangement;
    if (focused != nullptr && focused != pane) focused->setHasFocus (false);
    focused = pane;
    focused->setHasFocus (true);
    dock.setPaneHasFocus (focused == dock.currentPane());
    if (isShowing() && ! focused->hasKeyboardFocus (true)) focused->grabKeyboardFocus();
}

void MainView::FocusWatcher::mouseDown (const juce::MouseEvent& e)
{
    if (dynamic_cast<juce::TextEditor*> (e.originalComponent) != nullptr) return;
    auto* pane = dynamic_cast<Pane*> (e.originalComponent);
    if (pane == nullptr) pane = e.originalComponent->findParentComponentOfClass<Pane>();
    if (pane != nullptr) view.focus (pane);
}

void MainView::dockChanged()
{
    resized();
    const bool isLost = focused != &arrangement && focused != dock.currentPane() && focused != browserView.get();
    if (isLost || (dock.isMaximizedNow() && focused == &arrangement)) focus (dock.currentPane());
    dock.setPaneHasFocus (focused == dock.currentPane());
    workspace.hints.setViews (dock.isOpenNow() ? std::vector { std::array { View::steps, View::notes, View::mixer, View::sound }[(std::size_t) dock.current()] } : std::vector<View>());
    hints.refresh();
    commands.commandStatusChanged();
}

/** The song is always there, so it shows the track and time of a place wherever that is. */
void MainView::go (const Destination& d, bool toFront)
{
    const std::array editors { View::steps, View::notes, View::mixer, View::sound };
    const auto place = std::find (editors.begin(), editors.end(), d.view);
    Pane* pane = &arrangement;

    if (place != editors.end())
    {
        const auto e = (Editor) (place - editors.begin());
        if (toFront) dock.show (e);
        pane = dock.current() == e ? dock.currentPane() : nullptr;

        // The song shows it too, where it is and what it belongs to.
        const auto* clip = workspace.scene.clip (d.clip);
        arrangement.reveal ({ .track = d.track, .range = clip != nullptr ? std::optional (TimeRange { clip->start, clip->end() }) : std::nullopt });
    }

    if (pane == nullptr) return;
    if (toFront) focus (pane);
    pane->reveal (d);
}

void MainView::showEditor (Editor e, bool shouldMaximize)
{
    // The key of the editor that is already in use puts it away again.
    if (! shouldMaximize && dock.isOpenNow() && dock.current() == e && focused == dock.currentPane())
    {
        if (dock.isMaximizedNow()) return dock.setMaximized (false);
        dock.setOpen (false);
        return focus (&arrangement);
    }

    dock.show (e);
    if (shouldMaximize) dock.setMaximized (! dock.isMaximizedNow());
    focus (dock.currentPane());
}

bool MainView::keyPressed (const juce::KeyPress& key)
{
    if (key != juce::KeyPress::escapeKey) return false;
    for (Pane* pane : { focused, (Pane*) &arrangement, dock.currentPane() }) if (pane != nullptr && pane->stepBack()) return true;
    if (dock.isMaximizedNow()) dock.setMaximized (false);
    return true;
}

void MainView::frame (double seconds)
{
    typing.releaseUnheld();
    if (host.exportProgress) transportBar.setExportProgress (host.exportProgress());
    if (seconds - lastStatus < 0.5 || ! host.audioStatus) return;
    lastStatus = seconds;
    const auto status = host.audioStatus();
    hints.setStatus ({ status.sampleRate, status.latencyMs, status.load, status.blockSize });

    if (status.problem.isEmpty()) deviceBar.hide();
    else                          deviceBar.show (status.problem, { { "Choose", [this] { perform (Action::settings); } } });
}

/** Says in the hint bar what an agent has just done or proposed, for when the panel is closed. */
void MainView::reviewChanged()
{
    transportBar.setReviewState (panel->isVisible(), review->waiting());

    const auto& all = host.proposals->all();
    if (const int latest = all.empty() ? 0 : all.back().number; std::exchange (proposalsSeen, latest) < latest)
        hints.say (toJuce (all.back().author + " proposes: " + all.back().label), false);

    const auto& steps = workspace.session.undoableSteps();
    if (const int now = workspace.session.revision(); std::exchange (revisionSeen, now) < now && ! steps.empty() && steps.back().revision == now && steps.back().author != "user")
        hints.say (toJuce (steps.back().author + ": " + steps.back().label), false);
}

void MainView::hintChanged()
{
    if (! workspace.hints.shows (Hints::Topic::spacePlays)) return playTip.hide();
    const auto play = getLocalArea (&transportBar, transportBar.playArea());
    playTip.show (Hints::textOf (Hints::Topic::spacePlays), { play.getX() - 8, play.getBottom() + 30 });       // below the button
}

/** For one round of listening to how fast the interface feels. One of these becomes the table. */
void MainView::showPaceMenu()
{
    juce::PopupMenu menu;
    for (const auto [name, pace] : { std::pair ("Quicker", 0.7), std::pair ("As designed", 1.0), std::pair ("Slower", 1.4) })
        menu.addItem (name, true, motion::pace == pace, [pace = pace] { motion::pace = pace; });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
}

void MainView::renameTrack (int number)
{
    if (const auto* t = workspace.scene.track (number))
        askForText (*this, "Rename track", t->name, [this, number] (juce::String name) { workspace.setProperty (trackRef (number), "name", name); });
}
}
