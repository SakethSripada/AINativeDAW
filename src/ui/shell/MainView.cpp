#include "MainView.h"
#include "ui/support/Prompt.h"

namespace daw::ui
{
MainView::MainView (commands::Session& session, Transport& transport, Host h)
    : workspace (session, transport, clock), host (std::move (h)), transportBar (workspace, [this] (Action a) { perform (a); }), arrangement (workspace)
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    setTitle ("Main window");

    for (auto* c : std::initializer_list<juce::Component*> { &menuBar, &transportBar, &arrangement, &splitter, &dock, &hints }) addAndMakeVisible (c);
    for (auto* bar : { &deviceBar, &questionBar })
    {
        addChildComponent (bar);
        bar->onVisibilityChanged = [this] { resized(); };
    }

    auto steps = std::make_unique<StepsView> (workspace);
    steps->onRenameTrack = [this] (int track) { renameTrack (track); };
    dock.setEditor (Editor::steps, std::move (steps));
    dock.setEditor (Editor::notes, std::make_unique<NotesView> (workspace));
    dock.onStateChanged = [this] { dockChanged(); };

    workspace.onProblem = [this] (juce::String text) { hints.say (text); };
    workspace.onOpenEditor = [this] (Editor e) { dock.show (e); focus (dock.currentPane()); };
    hints.onStatusClicked = [this] { perform (Action::audioSettings); };

    commands.registerAllCommandsForTarget (this);
    commands.setFirstCommandTarget (this);
    addKeyListener (commands.getKeyMappings());
    menuBar.setModel (&menus);

    addMouseListener (&focusWatcher, true);
    clock.add (*this);
    focus (&arrangement);
    setSize (1600, 1000);
}

MainView::~MainView()
{
    clock.remove (*this);
    removeMouseListener (&focusWatcher);
    removeKeyListener (commands.getKeyMappings());
    menuBar.setModel (nullptr);
    commands.setFirstCommandTarget (nullptr);
}

void MainView::resized()
{
    auto area = getLocalBounds();
    menuBar.setBounds (area.removeFromTop (size::menuBar));
    transportBar.setBounds (area.removeFromTop (size::transport));
    for (auto* bar : { &deviceBar, &questionBar }) if (bar->isVisible()) bar->setBounds (area.removeFromTop (size::noticeBar));
    hints.setBounds (area.removeFromBottom (size::hintBar).withTrimmedTop (1));

    const bool isMaximised = dock.isMaximisedNow(), isOpen = dock.isOpenNow();
    const int height = isMaximised ? area.getHeight() : isOpen ? juce::jlimit (Dock::smallest, juce::jmax (Dock::smallest, area.getHeight() - 160), dockHeight) : Dock::tabHeight;
    dock.setBounds (area.removeFromBottom (height));
    arrangement.setVisible (! isMaximised);
    splitter.setVisible (isOpen && ! isMaximised);
    if (! isMaximised)
    {
        splitter.setBounds (area.removeFromBottom (isOpen ? 5 : 1));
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
    const bool isLost = focused != &arrangement && focused != dock.currentPane();
    if (isLost || (dock.isMaximisedNow() && focused == &arrangement)) focus (dock.currentPane());
    dock.setPaneHasFocus (focused == dock.currentPane());
    commands.commandStatusChanged();
}

void MainView::showEditor (Editor e, bool shouldMaximise)
{
    // The key of the editor that is already in use puts it away again.
    if (! shouldMaximise && dock.isOpenNow() && dock.current() == e && focused == dock.currentPane())
    {
        if (dock.isMaximisedNow()) return dock.setMaximised (false);
        dock.setOpen (false);
        return focus (&arrangement);
    }

    dock.show (e);
    if (shouldMaximise) dock.setMaximised (! dock.isMaximisedNow());
    focus (dock.currentPane());
}

bool MainView::keyPressed (const juce::KeyPress& key)
{
    if (key != juce::KeyPress::escapeKey) return false;
    for (Pane* pane : { focused, (Pane*) &arrangement, dock.currentPane() }) if (pane != nullptr && pane->stepBack()) return true;
    if (dock.isMaximisedNow()) dock.setMaximised (false);
    return true;
}

void MainView::frame (double seconds)
{
    if (host.exportProgress) transportBar.setExportProgress (host.exportProgress());
    if (seconds - lastStatus < 0.5 || ! host.audioStatus) return;
    lastStatus = seconds;
    const auto status = host.audioStatus();
    hints.setStatus ({ status.sampleRate, status.latencyMs, status.load, status.blockSize });

    if (status.problem.isEmpty()) deviceBar.hide();
    else                          deviceBar.show ("No sound: " + status.problem, { { "Choose device", [this] { perform (Action::audioSettings); } } });
}

void MainView::renameTrack (int number)
{
    if (const auto* t = workspace.scene.track (number))
        askForText (*this, "Rename track", t->name, [this, number] (juce::String name) { workspace.setProperty (trackRef (number), "name", name); });
}
}
