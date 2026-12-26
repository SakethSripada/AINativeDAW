#include "MainView.h"
#include "commands/TrackCommands.h"
#include "ui/audio/MashupPanel.h"
#include "ui/support/TrackActions.h"
#include "ui/support/TrackMenu.h"

/** Who performs each action. MainView.cpp has the views and the focus. */
namespace daw::ui
{
void MainView::getAllCommands (juce::Array<juce::CommandID>& ids)
{
    for (auto& a : allActions()) ids.add ((int) a.action);
}

void MainView::getCommandInfo (juce::CommandID id, juce::ApplicationCommandInfo& info)
{
    const auto action = (Action) id;
    const auto* details = findAction (action);
    if (details == nullptr) return;
    info.setInfo (details->name, details->name, areaOf (*details), 0);
    for (auto& key : details->keys) info.defaultKeypresses.add (key);
    info.setActive (canPerform (action));

    if (action == Action::loop)         info.setTicked (workspace.transport.isLooping());
    if (action == Action::loopSong)     info.setTicked (workspace.transport.loopMode() == LoopMode::song);
    if (action == Action::loopClip)     info.setTicked (workspace.transport.loopMode() == LoopMode::clip);
    if (action == Action::countIn)      info.setTicked (workspace.recording.hasCountIn());
    if (action == Action::writeAutomation) info.setTicked (workspace.writesAutomation());
    if (action == Action::keepPasses)   info.setTicked (workspace.recording.keepsPassesAsTakes());
    if (action == Action::metronome)    info.setTicked (workspace.transport.isMetronomeOn());
    if (action == Action::toggleBrowser) info.setTicked (allViews.isInFront (View::library));
    if (action == Action::showReview)   info.setTicked (allViews.isInFront (View::proposals));
    if (action == Action::showHistory)  info.setTicked (allViews.isInFront (View::history));
    if (action == Action::freezeTrack)  info.setTicked (canPerform (action) && trackactions::areFrozen (workspace, trackactions::chosen (workspace, workspace.selection.track())));
    if (action == Action::ownWindow)    info.setTicked (allViews.isInWindow (focused()));
    if (action == Action::toggleDock)   info.setTicked (allViews.isInFront (lastEditor));
}

bool MainView::perform (const InvocationInfo& info)
{
    perform ((Action) info.commandID);
    return true;
}

bool MainView::canPerform (Action a) const
{
    const auto group = (int) a & 0xff00;
    const bool hasTrack = workspace.selection.track() > 0;

    switch (a)
    {
        case Action::undo:              return isBusy() || workspace.session.canUndo();
        case Action::redo:              return workspace.session.canRedo();
        case Action::repeatTo16:
        case Action::repeatTo32:
        case Action::repeatTo64:        return workspace.scene.length() > 0 && workspace.scene.bars().barAt (workspace.scene.length() - 1) < repeatedLength (a);
        case Action::zoomIn:
        case Action::zoomOut:
        case Action::zoomToFit:         return true;
        case Action::zoomToSelection:   return focusedPane().canPerform (a);
        case Action::addTrack:
        case Action::addGroup:          return true;
        case Action::groupTracks:
        case Action::duplicateTrack:
        case Action::deleteTrack:
        case Action::renameTrack:
        case Action::muteTrack:
        case Action::soloTrack:
        case Action::armTrack:
        case Action::renderTrack:
        case Action::previousTrack:
        case Action::nextTrack:         return hasTrack;
        case Action::freezeTrack:       return hasTrack && trackactions::canFreeze (workspace.scene, trackactions::chosen (workspace, workspace.selection.track()));
        case Action::showAutomation:
        case Action::addDevice:         return workspace.selection.track() != 0;
        case Action::newSection:
        case Action::showTouched:
        case Action::writeAutomation:
        case Action::makeUnique:        return arrangement->canPerform (a);
        case Action::showReview:
        case Action::showHistory:       return review != nullptr;
        case Action::ownWindow:         return allViews.isInWindow (focused()) || allViews.canDetach (focused());
        case Action::toggleBrowser:
        case Action::findInBrowser:     return allViews.has (View::library);
        case Action::acceptProposal:
        case Action::rejectProposal:
        case Action::hearProposal:
        case Action::nextChange:
        case Action::previousChange:    return allViews.isInFront (View::proposals) && review->shown() != nullptr;
        default:                        break;
    }

    if (group == 0x1000 || group == 0x1200 || group == 0x1300 || group == 0x1400 || group == 0x1900) return true;
    return focusedPane().canPerform (a) || patternActions.canPerform (a);
}

void MainView::perform (Action a)
{
    ValueControl::finishWheelEdit();
    const auto group = (int) a & 0xff00;

    // Nothing else can be changed in the middle of a drag, of notes as of a view. Undo then means taking the drag back.
    if (isBusy() && group != 0x1200)
    {
        if (a == Action::undo) stepBackAnywhere();
        return;
    }

    if (group == 0x1000 || a == Action::openDemo) { if (app.perform) app.perform (a); }
    else if (a == Action::undo)     workspace.undo();
    else if (a == Action::redo)     workspace.redo();
    else if (const int bars = repeatedLength (a)) workspace.run ("Repeat the song", "song.repeat(to=" + juce::String (bars) + "bar)");
    else if (performTransport (a) || performView (a) || performTrack (a) || performReview (a)) {}
    else if (a == Action::makeUnique || a == Action::newSection || a == Action::showTouched || a == Action::writeAutomation) arrangement->performAction (a);
    else if (focusedPane().canPerform (a))           focusedPane().performAction (a);
    else if (patternActions.canPerform (a))     patternActions.perform (a, *this);

    hints.refresh();
    commands.commandStatusChanged();
}

bool MainView::performTransport (Action a)
{
    auto& transport = workspace.transport;

    switch (a)
    {
        case Action::play:
            // Without a sound card the playhead would stand still, so what is missing is said instead.
            if (const auto problem = app.audioStatus && ! transport.isPlaying() ? app.audioStatus().problem : juce::String(); problem.isNotEmpty()) hints.say (problem, true);
            else transport.togglePlay();
            break;
        case Action::returnToStart:     transport.returnToStart(); break;
        case Action::loop:              loopSelection(); break;
        case Action::loopClip:          workspace.loopCurrentClip(); break;
        case Action::loopSong:          transport.setLoopMode (LoopMode::song); break;
        case Action::keepPasses:        workspace.recording.setKeepsPassesAsTakes (! workspace.recording.keepsPassesAsTakes()); break;
        case Action::record:            workspace.recording.toggle(); break;
        case Action::countIn:           workspace.recording.setCountIn (! workspace.recording.hasCountIn()); break;
        case Action::metronome:         transport.setMetronome (! transport.isMetronomeOn()); break;

        case Action::typingKeyboard:
            typing.setOn (! typing.isOn());
            transportBar.setTyping (typing.isOn());
            break;

        case Action::playFromSelection:
            if (const auto range = arrangement->selectedRange()) transport.setPosition (range->start);
            if (! transport.isPlaying()) transport.play();
            break;

        default: return false;
    }

    return true;
}

/** With nothing new selected it turns the loop on or off. */
void MainView::loopSelection()
{
    auto& transport = workspace.transport;
    const auto range = arrangement->selectedRange();
    const bool isLooped = range && transport.isLooping() && Transport::Range { range->start, range->end } == transport.loopRange();
    if (! range || isLooped) return transport.setLooping (! transport.isLooping());

    transport.setLoopRange ({ range->start, range->end });
    transport.setLooping (true);
}

/** The length that an action repeats the song to, in bars. 0 for other actions. */
int MainView::repeatedLength (Action a)
{
    return a == Action::repeatTo16 ? 16 : a == Action::repeatTo32 ? 32 : a == Action::repeatTo64 ? 64 : 0;
}

bool MainView::performView (Action a)
{
    switch (a)
    {
        case Action::showArrangement:   if (allViews.isMaximized()) allViews.maximize (focused(), false); show (View::song); break;
        case Action::showSteps:         toggle (View::steps, false); break;
        case Action::showNotes:         toggle (View::notes, false); break;
        case Action::showMixer:         toggle (View::mixer, false); break;
        case Action::showDevices:       toggle (View::sound, false); break;
        case Action::maximizeSteps:     toggleMaximized (View::steps); break;
        case Action::maximizeNotes:     toggleMaximized (View::notes); break;
        case Action::maximizeMixer:     toggleMaximized (View::mixer); break;
        case Action::maximizeDevices:   toggleMaximized (View::sound); break;
        case Action::nextView:          focus (neighborOf (focused(), 1)); break;
        case Action::previousView:      focus (neighborOf (focused(), -1)); break;
        case Action::toggleDock:        toggleEditors(); break;
        case Action::ownWindow:         toggleWindow (focused()); break;
        case Action::motionPace:        showPaceMenu(); break;
        case Action::toggleBrowser:     toggle (View::library, true); break;
        case Action::findInBrowser:     show (View::library); library()->startSearch(); break;
        case Action::mixSongs:          showMashup (workspace, *this); break;

        case Action::pointerTool:
        case Action::drawTool:
        case Action::sliceTool:
            // An editor with tools of its own keeps them apart from those of the song.
            if (focusedPane().canPerform (a)) { focusedPane().performAction (a); break; }
            workspace.setTool (a == Action::pointerTool ? Tool::pointer : a == Action::drawTool ? Tool::draw : Tool::slice);
            break;

        case Action::zoomIn:
        case Action::zoomOut:
        case Action::zoomToFit:         (focusedPane().canPerform (a) ? focusedPane() : *arrangement).performAction (a); break;
        default:                        return false;
    }

    return true;
}

/** The view after or before one, among those that can be seen. */
View MainView::neighborOf (View v, int by) const
{
    const auto all = allViews.inFront();
    const auto at = std::find (all.begin(), all.end(), v) - all.begin(), count = (std::ptrdiff_t) all.size();
    return all[(std::size_t) ((at + by + count) % count)];
}

bool MainView::performReview (Action a)
{
    if (! canPerform (a)) return false;

    switch (a)
    {
        case Action::showReview:        toggle (View::proposals, true); break;
        case Action::showHistory:       toggle (View::history, true); break;
        case Action::acceptProposal:    review->accept(); break;
        case Action::rejectProposal:    review->reject(); break;
        case Action::hearProposal:      review->listenToProposed (! review->isListeningToProposed()); break;
        case Action::nextChange:        proposals()->changes().step (1); break;
        case Action::previousChange:    proposals()->changes().step (-1); break;
        default:                        return false;
    }

    return true;
}

bool MainView::performTrack (Action a)
{
    const int number = workspace.selection.track();
    const auto* t = workspace.scene.track (number);

    if (a == Action::addTrack)
    {
        arrangement->performAction (a);
        return true;
    }

    if (a == Action::addDevice)
    {
        const auto anchor = allViews.isInFront (View::sound) ? View::sound : focused();
        const auto& pane = *allViews.pane (anchor);
        const auto& below = allViews.isInWindow (anchor) ? *pane.getParentComponent() : static_cast<const juce::Component&> (*host.groupOf (anchor));
        pick ({ .what = PickerRequest::What::effect, .track = number, .afterDevice = workspace.selection.device(),
                .from = below.localAreaToGlobal (below.getLocalBounds().withHeight (layout::tabRow).withSizeKeepingCentre (4, layout::tabRow)) });
        return true;
    }

    if (a == Action::addGroup)
    {
        if (const auto added = workspace.perform<commands::TrackGroup> ({ "Group", {} })) workspace.open ({ .track = added->number });
        return true;
    }

    if (a == Action::showAutomation)
    {
        arrangement->toggleAutomation (number);
        return true;
    }

    if (t == nullptr) return false;
    const auto chosen = trackactions::chosen (workspace, number);

    switch (a)
    {
        case Action::groupTracks:       trackactions::group (workspace, chosen); break;
        case Action::duplicateTrack:    trackactions::duplicate (workspace, chosen); break;
        case Action::deleteTrack:       trackactions::remove (workspace, chosen); break;
        case Action::renameTrack:       askForTrackName (workspace, *this, number); break;
        case Action::muteTrack:         trackactions::toggleMute (workspace, chosen); break;
        case Action::soloTrack:         trackactions::toggleSolo (workspace, chosen); break;
        case Action::freezeTrack:       trackactions::toggleFreeze (workspace, chosen); break;
        case Action::renderTrack:       trackactions::render (workspace, chosen); break;
        case Action::armTrack:          for (const bool isArmed = workspace.recording.isArmed (number); int n : chosen) workspace.recording.setArmed (n, ! isArmed); break;

        case Action::previousTrack:
        case Action::nextTrack:
        {
            const auto& list = workspace.scene.trackList();
            const int next = (int) (t - list.data()) + (a == Action::nextTrack ? 1 : -1);
            if (next >= 0 && next < (int) list.size()) workspace.selectTrack (list[(std::size_t) next].number);
            break;
        }

        default: return false;
    }

    return true;
}
}
