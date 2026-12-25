#include "MainView.h"
#include "commands/RenderJobs.h"
#include "devices/DevicePlugin.h"
#include "engine/EngineHost.h"
#include "ui/library/Adding.h"
#include "ui/library/Picker.h"
#include "ui/devices/plugins/PluginsMenu.h"
#include "ui/devices/DevicesView.h"
#include "ui/devices/frame/DeviceWindow.h"
#include "ui/devices/plugins/PluginWindow.h"
#include "ui/mixer/MixerView.h"
#include "ui/notes/NotesView.h"
#include "ui/shell/LayoutMenu.h"
#include "ui/steps/StepsView.h"
#include "ui/support/PointerMenu.h"

namespace daw::ui
{
MainView::MainView (commands::Session& session, Transport& transport, Host h)
    : workspace (session, transport, clock), app (std::move (h)), transportBar (workspace, [this] (Action a) { perform (a); }, [this] { return pluginsMenu (workspace, *this); }),
      allViews (app.layouts != nullptr ? *app.layouts : ownLayouts),
      ownWindows (allViews, { *this, [this] (View v) { focus (v); }, [this] (const Drop& drop) { return adding::run (workspace, drop.label, drop.script); },
                              [this] (const juce::String& problem) { workspace.report ({ problem.toStdString() }); },
                              [this] (const LibraryItems& items) { placed (items); }, { commands.getKeyMappings(), &typing } }), lastFocused { View::song }
{
    setTitle ("Main window");
    for (auto* c : std::initializer_list<juce::Component*> { &logo, &transportBar, &host, &hints }) addAndMakeVisible (c);
    for (auto* bar : { &deviceBar, &questionBar, &loudBar })
    {
        addChildComponent (bar);
        bar->onVisibilityChanged = [this] { resized(); };
    }

    addViews();
    host.onChosen = [this] (View v) { focus (allViews.isInFront (v) ? v : focused()); };
    host.onDragStarted = [this] { if (isShowing()) grabKeyboardFocus(); };
    dropGuide.onDrop = [this] (const Drop& drop) { return adding::run (workspace, drop.label, drop.script); };
    dropGuide.onProblem = [this] (const juce::String& problem) { workspace.report ({ problem.toStdString() }); };

    workspace.onProblem = [this] (juce::String text) { hints.say (text); ownWindows.say (text, true); };
    hints.onCancelWork = [this] { workspace.session.renderJobs().cancel(); };
    workspace.onDone = [this] (juce::String text) { hints.say (text, false); ownWindows.say (text, false); };
    workspace.onGo = [this] (const Destination& d, bool toFront) { go (d, toFront); };
    workspace.onNameTrack = [this] (int track) { if (arrangement->isShowing()) arrangement->nameTrack (track); };
    workspace.onShowAutomation = [this] (AutomationKey key) { arrangement->showAutomation (key); };
    hints.onStatusClicked = [this] { perform (Action::settings); };
    menus.onMenu = [this] (juce::PopupMenu& menu, const juce::String& name) { addToMenu (menu, name); };

    workspace.addListener (this);                       // after the views, which show the change by then
    if (app.deviceWindows.isNotEmpty()) WindowMemory::get().fromText (app.deviceWindows);
    WindowMemory::get().onChanged = app.deviceWindowsChanged;

    commands.registerAllCommandsForTarget (this);
    commands.setFirstCommandTarget (this);
    addKeyListener (commands.getKeyMappings());
    addKeyListener (&typing);                           // the last one is asked first
    menus.templates = app.templates;
    menus.onTemplate = app.newFromTemplate;
    menus.recentSongs = app.recentSongs;
    menus.plugins = [this] { return pluginsMenu (workspace, *this); };
    if (app.hasSystemMenuBar)
        menus.setInSystemBar();
    else
    {
        addAndMakeVisible (menuBar);
        menuBar.setModel (&menus);
    }

    setPluginWindowFactory (session.project().edit().engine, [this] (te::Plugin& plugin)
    {
        // Space still plays in both.
        if (auto window = DeviceWindow::create (workspace, plugin, *this)) { window->addKeyListener (commands.getKeyMappings()); return window; }
        return PluginWindow::create (plugin, &workspace, commands.getKeyMappings());
    });

    clock.add (*this);
    allViews.addListener (this);
    setSize (1600, 1000);
    focus (View::song);
    if (review != nullptr) reviewChanged();
}

void MainView::addViews()
{
    auto song = std::make_unique<ArrangementView> (workspace);
    arrangement = song.get();
    allViews.add (View::song, std::move (song));

    auto notes = std::make_unique<NotesView> (workspace);
    notes->onContentChanged = [this] (bool isAudio) { allViews.setTitle (View::notes, isAudio ? "Audio" : layout::infoOf (View::notes).title); };
    allViews.add (View::notes, std::move (notes));
    allViews.add (View::steps, std::make_unique<StepsView> (workspace));
    allViews.add (View::sound, std::make_unique<DevicesView> (workspace));
    auto mixer = std::make_unique<MixerView> (workspace);
    mixer->setChoices (MixerChoices::fromText (app.mixerChoices));
    mixer->onChoices = [this] (const MixerChoices& c) { if (app.mixerChosen) app.mixerChosen (c.toText()); };
    allViews.add (View::mixer, std::move (mixer));

    if (app.proposals != nullptr)
    {
        review = std::make_unique<Review> (workspace, *app.proposals);
        allViews.add (View::proposals, std::make_unique<ProposalsView> (*review, clock, [this] (Action a) { perform (a); }));
        allViews.add (View::history, std::make_unique<HistoryView> (*review));
        revisionSeen = workspace.session.revision();
        review->addListener (this);
    }

    if (app.browser)
    {
        allViews.add (View::library, std::make_unique<LibraryView> (workspace, *app.browser));
        workspace.onAudition = [this, &player = app.browser->player] (const presets::Preset* preset)
        {
            if (preset == nullptr) return player.stop();
            player.play (Previews::requestFor (*preset, commands::fitFor (workspace.session.project(), workspace.transport.position())));
        };
        app.browser->player.onProblem = [this] (juce::String text) { hints.say (std::move (text)); };
    }
}

MainView::~MainView()
{
    allViews.removeListener (this);
    workspace.removeListener (this);
    if (review != nullptr) review->removeListener (this);
    auto& edit = workspace.session.project().edit();
    for (auto* window : te::PluginWindowState::getAllWindows (edit)) window->closeWindowExplicitly();
    setPluginWindowFactory (edit.engine, {});
    clock.remove (*this);
    removeKeyListener (&typing);
    removeKeyListener (commands.getKeyMappings());
    menuBar.setModel (nullptr);
    commands.setFirstCommandTarget (nullptr);
}

void MainView::resized()
{
    auto area = getLocalBounds();
    coverWithGuide();
    if (openPicker != nullptr) openPicker->setBounds (area);

    if (! app.hasSystemMenuBar)
    {
        auto row = area.removeFromTop (size::menuBar).withTrimmedLeft (size::gap);
        logo.setBounds (row.removeFromLeft (LogoButton::width));
        menuBar.setBounds (row);
        transportBar.setBounds (area.removeFromTop (size::transport));
    }
    else
    {
        auto row = area.removeFromTop (size::transport);
        logo.setBounds (row.removeFromLeft (size::gap + LogoButton::width).withTrimmedLeft (size::gap).reduced (0, 7));
        transportBar.setBounds (row);
    }

    hints.setBounds (area.removeFromBottom (size::hintBar));
    area.reduce (size::gutter, 0);

    for (auto* bar : { &deviceBar, &questionBar, &loudBar })
    {
        if (! bar->isVisible()) continue;
        bar->setBounds (area.removeFromTop (size::noticeBar));
        area.removeFromTop (size::gutter);
    }

    host.setBounds (area);
}

//==============================================================================
void MainView::focus (View v)
{
    if (const auto before = focused(); before != v) allViews.pane (before)->setHasFocus (false);
    std::erase (lastFocused, v);
    lastFocused.insert (lastFocused.begin(), v);
    if ((v == View::steps || v == View::notes || v == View::sound || v == View::mixer) && ! allViews.isInWindow (v)) lastEditor = v;

    auto& pane = focusedPane();
    pane.setHasFocus (true);
    host.setFocused (v);
    if (! pane.isShowing() || pane.hasKeyboardFocus (true)) return;
    ownWindows.toFront (v);
    pane.grabKeyboardFocus();
}

/** A view in a window of its own keeps out of this, or a click here would bring that window to the front. */
void MainView::takeFocus()
{
    for (auto v : lastFocused) if (allViews.isInFront (v) && ! allViews.isInWindow (v)) return focus (v);
    for (auto v : allViews.inFront()) if (! allViews.isInWindow (v)) return focus (v);
}

void MainView::paneClicked (Pane& pane)
{
    if (const auto v = allViews.viewOf (&pane)) focus (*v);
}

/** Whatever was moved, one that can be seen has the keyboard: the last one that had it, if it is still there. */
void MainView::viewsChanged (bool)
{
    ownWindows.update (*this);
    const auto inFront = allViews.inFront();
    if (! allViews.isInFront (focused()))
    {
        const auto next = std::find_if (lastFocused.begin(), lastFocused.end(), [&] (View v) { return allViews.isInFront (v); });
        if (next != lastFocused.end()) focus (*next);
        else if (! inFront.empty())    focus (inFront.front());
    }

    const int track = workspace.target().track;
    const bool isSteps = allViews.isInFront (View::steps), isNotes = allViews.isInFront (View::notes);
    if (track != 0 && track == editedTrack && isSteps != isNotes)
    {
        const auto shown = isSteps ? View::steps : View::notes;
        if (shown == workspace.viewFor (track)) editorOf.erase (track); else editorOf[track] = shown;
    }

    if (review != nullptr) review->setOpen (allViews.isInFront (View::proposals));
    transportBar.setReviewState (allViews.isInFront (View::proposals), review != nullptr ? review->waiting() : 0);
    transportBar.setOpenViews (inFront);
    hints.refresh();
    commands.commandStatusChanged();
}

/** Steps and the piano roll take each other's place, so that a track opens in the one that fits it, or
    in the one that was last chosen for it. */
void MainView::targetChanged()
{
    const auto [track, pattern] = std::pair (workspace.target().track, workspace.target().pattern);
    const bool isSamePattern = std::exchange (editedPattern, pattern) == pattern && pattern > 0;
    if (std::exchange (editedTrack, track) == track || track == 0 || isSamePattern) return;     // another row of what is shown already

    const auto own = editorOf.find (track);
    const auto fitting = own != editorOf.end() ? own->second : workspace.viewFor (track);
    if (fitting != View::steps && fitting != View::notes) return;

    const auto other = fitting == View::steps ? View::notes : View::steps;
    const auto* group = allViews.layout().group (fitting);
    if (group == nullptr || group != allViews.layout().group (other) || ! allViews.isInFront (other)) return;

    const bool hadFocus = focused() == other;
    allViews.open (fitting);
    if (hadFocus) focus (fitting);
}

/** The song shows a place too, wherever that is: its track, and when it is. */
void MainView::go (const Destination& d, bool toFront)
{
    if (toFront) show (d.view);

    if (d.view != View::song)
    {
        const auto* clip = workspace.scene.clip (d.clip);
        arrangement->reveal ({ .track = d.track, .range = clip != nullptr ? std::optional (TimeRange { clip->start, clip->end() }) : std::nullopt });
    }

    if (allViews.isInFront (d.view)) allViews.pane (d.view)->reveal (d);
}

void MainView::beginNew()
{
    if (const auto* group = allViews.layout().group (View::steps); group != nullptr && ! group->isFolded) show (View::steps);
}

void MainView::show (View v)
{
    allViews.open (v);
    if (! allViews.isInFront (v)) return;
    ownWindows.toFront (v);
    focus (v);
}

/** Its key opens a view, and puts it away again if it is in use already. */
void MainView::toggle (View v, bool shouldClose)
{
    if (! allViews.isInFront (v) || (focused() != v && ! shouldClose)) return show (v);
    if (allViews.isInWindow (v)) return allViews.close (v);
    if (allViews.isMaximized()) return allViews.maximize (v, false);
    if (shouldClose) allViews.close (v); else allViews.fold (v);
}

void MainView::toggleWindow (View v)
{
    if (allViews.isInWindow (v)) allViews.dock (v); else allViews.detach (v);
    if (allViews.isInFront (v)) focus (v);
}

void MainView::toggleMaximized (View v)
{
    if (allViews.layout().isDetached (v))
    {
        show (v);
        return ownWindows.toggleMaximized (v);
    }

    allViews.maximize (v, allViews.layout().maximized != v);
    focus (v);
}

/** Folds the editor that was used last, with the tabs beside it, or opens it again. */
void MainView::toggleEditors()
{
    if (allViews.layout().isDetached (lastEditor))
        for (auto v : { View::steps, View::notes, View::sound, View::mixer }) if (allViews.isOpen (v)) lastEditor = v;
    if (allViews.layout().isDetached (lastEditor)) return;
    if (allViews.isInFront (lastEditor)) allViews.fold (lastEditor); else allViews.open (lastEditor);
}

/** A view or an edge in the hand comes first, then the pane with the keyboard, then all others that can be seen, since the mouse may be busy in any of them. */
bool MainView::stepBackAnywhere()
{
    if (host.cancelDrag() || focusedPane().stepBack()) return true;
    for (auto v : allViews.inFront()) if (v != focused() && allViews.pane (v)->stepBack()) return true;
    return false;
}

bool MainView::keyPressed (const juce::KeyPress& key)
{
    if (key != juce::KeyPress::escapeKey) return false;
    if (stepBackAnywhere()) return true;
    if (allViews.isMaximized()) allViews.maximize (focused(), false);
    return true;
}

std::function<void (juce::File)> MainView::folderReceiver()
{
    if (! allViews.isInFront (View::library)) return {};
    return [this] (juce::File folder) { library()->addFolder (folder); };
}

void MainView::frame (double seconds)
{
    typing.releaseUnheld();
    hints.frame();
    ownWindows.update (*this);
    ownWindows.frame();
    const auto& jobs = workspace.session.renderJobs();
    hints.setWork (jobs.isBusy() ? toJuce (jobs.label()) : juce::String(), jobs.progress());
    if (app.exportProgress) transportBar.setExportProgress (app.exportProgress());
    checkPeaks (seconds);
    if (seconds - lastStatus < 0.5 || ! app.audioStatus) return;
    lastStatus = seconds;
    const auto status = app.audioStatus();
    hints.setStatus ({ status.sampleRate, status.latencyMs, status.load, status.blockSize });

    if (status.problem.isEmpty()) deviceBar.hide();
    else                          deviceBar.show (status.problem, { { "Choose", [this] { perform (Action::settings); } } });
}

void MainView::checkPeaks (double seconds)
{
    if (seconds - lastPeakCheck < 0.25) return;
    lastPeakCheck = seconds;

    const auto hasLimiter = [this]
    {
        for (auto* plugin : workspace.session.project().edit().getMasterPluginList())
        {
            if (! plugin->isEnabled()) continue;
            if (dynamic_cast<te::ExternalPlugin*> (plugin) != nullptr) return true;         // it may well be one
            if (const auto* device = dynamic_cast<devices::DevicePlugin*> (plugin); device != nullptr && device->type() != nullptr && device->type()->id == "limiter") return true;
        }
        return false;
    };

    constexpr float noticeable = 0.5f;                  // dB over what the output can play
    if (! mayWarnOfPeaks || workspace.levels.master().highest < noticeable || hasLimiter()) return loudBar.hide();

    loudBar.show ("Output is clipping", {
        { "Add a limiter", [this]
          {
              workspace.run ("Add a limiter to the master", "device.add(master, 'limiter')");
              workspace.levels.clearHighest (masterChannel);
              loudBar.hide();
          } },
        { "Ignore", [this] { mayWarnOfPeaks = false; loudBar.hide(); } } });
}

/** What the list of actions can't say: where the view in use goes, and the layouts. */
void MainView::addToMenu (juce::PopupMenu& menu, const juce::String& name)
{
    if (name != "View") return;
    menu.addSeparator();
    menu.addSubMenu (allViews.title (focused()) + " view", layoutmenu::forView (allViews, focused()));
    menu.addSubMenu ("Layout", layoutmenu::forLayouts (allViews, *this));
}

/** Says in the hint bar what an agent has just done or proposed, for when neither list is open. */
void MainView::reviewChanged()
{
    transportBar.setReviewState (allViews.isInFront (View::proposals), review->waiting());

    // A new proposal asks for a decision, so it comes before the history if their group is in use.
    const auto* group = allViews.solved().groupOf (allViews.root(), View::proposals);
    if (const int waiting = review->waiting(); waiting > std::exchange (waitingSeen, waiting) && group != nullptr && ! group->isFolded) allViews.open (View::proposals);


    const auto& all = app.proposals->all();
    if (const int latest = all.empty() ? 0 : all.back().number; std::exchange (proposalsSeen, latest) < latest)
        hints.say (toJuce (all.back().author + " proposes: " + all.back().label), false);

    const auto& steps = workspace.session.undoableSteps();
    if (const int now = workspace.session.revision(); std::exchange (revisionSeen, now) < now && ! steps.empty() && steps.back().revision == now && steps.back().author != "user")
        showAdded (steps.back());
}

/** What somebody else has added comes into view. While the hands are busy it is only offered. */
void MainView::showAdded (const commands::Step& step)
{
    auto text = toJuce (step.author + ": " + step.label);
    const auto added = workspace.placeOfAdded (step.changes);
    if (! added) return hints.say (text, false);

    const auto* clip = workspace.scene.clip (added->clip);
    const Destination place { .track = added->track, .range = clip != nullptr ? std::optional (TimeRange { clip->start, clip->end() }) : std::nullopt };
    const bool isBusy = workspace.transport.isPlaying() || workspace.session.isInGesture() || juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()
                     || dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr;
    if (isBusy) return hints.say (text + ". Click here to see it", false, [this, place] { workspace.reveal (place); });
    workspace.reveal (place);
    hints.say (text, false);
}

/** For one round of listening to how fast the interface feels. One of these becomes the table. */
void MainView::showPaceMenu()
{
    juce::PopupMenu menu;
    for (const auto [name, pace] : { std::pair ("Quicker", 0.7), std::pair ("As designed", 1.0), std::pair ("Slower", 1.4) })
        menu.addItem (name, true, motion::pace == pace, [pace = pace] { motion::pace = pace; });
    menu.showMenuAsync (menuAtPointer());
}
}
