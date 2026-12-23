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

    for (auto* c : std::initializer_list<juce::Component*> { &menuBar, &transportBar, &arrangement, &splitter, &dock, &hints }) addAndMakeVisible (c);
    addChildComponent (deviceBar);

    auto steps = std::make_unique<StepsView> (workspace);
    steps->onRenameTrack = [this] (int track) { renameTrack (track); };
    dock.setEditor (Editor::steps, std::move (steps));
    dock.setEditor (Editor::notes, std::make_unique<NotesView> (workspace));

    auto mixer = std::make_unique<MixerView> (workspace);
    mixer->onRenameTrack = [this] (int track) { renameTrack (track); };
    dock.setEditor (Editor::mixer, std::move (mixer));
    dock.setEditor (Editor::devices, std::make_unique<DevicesView> (workspace));
    dock.onStateChanged = [this] { dockChanged(); };

    workspace.onProblem = [this] (juce::String text) { hints.say (text); };
    workspace.onOpenEditor = [this] (Editor e) { dock.show (e); focus (dock.currentPane()); };
    deviceBar.onChoose = hints.onStatusClicked = [this] { perform (Action::audioSettings); };

    commands.registerAllCommandsForTarget (this);
    commands.setFirstCommandTarget (this);
    addKeyListener (commands.getKeyMappings());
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
    auto& edit = workspace.session.project().edit();
    for (auto* window : te::PluginWindowState::getAllWindows (edit)) window->closeWindowExplicitly();
    setPluginWindowFactory (edit.engine, {});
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
    if (deviceBar.isVisible()) deviceBar.setBounds (area.removeFromTop (size::deviceBar));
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
    if (seconds - lastStatus < 0.5 || ! host.audioStatus) return;
    lastStatus = seconds;
    const auto status = host.audioStatus();
    hints.setStatus ({ status.sampleRate, status.latencyMs, status.load, status.blockSize });
    if (deviceBar.setProblem (status.problem)) resized();
}

void MainView::renameTrack (int number)
{
    if (const auto* t = workspace.scene.track (number))
        askForText (*this, "Rename track", t->name, [this, number] (juce::String name) { workspace.setProperty (trackRef (number), "name", name); });
}
}
