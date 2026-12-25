#pragma once

#include "engine/AudioDevice.h"
#include "ui/arrangement/ArrangementView.h"
#include "ui/devices/plugins/PluginSearchMenu.h"
#include "ui/library/LibraryView.h"
#include "ui/review/HistoryView.h"
#include "ui/review/ProposalsView.h"
#include "ui/shell/HintBar.h"
#include "ui/shell/LayoutHost.h"
#include "ui/shell/LogoButton.h"
#include "ui/shell/Menus.h"
#include "ui/shell/NoticeBar.h"
#include "ui/shell/TransportBar.h"
#include "ui/shell/TypingKeys.h"
#include "ui/shell/ViewWindow.h"
#include "ui/shell/WindowRoot.h"
#include "ui/support/FloatingWindow.h"
#include "ui/support/PatternActions.h"

namespace daw::ui
{
class Picker;

/** The main window for one open project: the bars at its top and bottom, and between them the
    views, which it makes. It decides which of them has the keyboard and sends every action, from
    a key, menu or button, to whoever performs it. */
class MainView final : public WindowRoot, public juce::ApplicationCommandTarget, private Views::Listener, private FrameClock::Client, private Review::Listener,
                       private Workspace::Listener
{
public:
    /** What only the application can do. */
    struct Host
    {
        std::function<void (Action)> perform;               // new, open, save, save as, export, audio settings, quit
        std::function<AudioDeviceStatus()> audioStatus;
        std::function<std::optional<float>()> exportProgress;
        ai::Proposals* proposals = nullptr;                 // must outlive the view; without it there is no history either
        std::optional<LibraryView::Host> browser;           // without it there is no library, and nothing to choose from
        Layouts* layouts = nullptr;                         // must outlive the view; without it the layout ends with the view
        juce::String deviceWindows;                         // the page and size that each kind of device had last
        std::function<void (const juce::String&)> deviceWindowsChanged;
        std::function<std::array<juce::StringArray, 2>()> templates;        // see Menus
        std::function<void (const juce::String&)> newFromTemplate;
        juce::String mixerChoices;                          // what it shows, also of earlier sessions
        std::function<void (const juce::String&)> mixerChosen;
        std::function<juce::PopupMenu()> recentSongs;
        std::function<void (juce::File)> openProject;       // instead of the one that is open
        bool hasSystemMenuBar = false;                      // the menus are not in the window then, see menuModel()
    };

    MainView (commands::Session&, Transport&, Host);
    ~MainView() override;

    juce::MenuBarModel& menuModel()             { return menus; }

    /** What a Mac adds to the menu with the program's name. */
    juce::PopupMenu applicationMenu() const     { return menus.menuOf ({ Action::about, Action::none, Action::settings }); }
    Workspace& state()                          { return workspace; }
    FrameClock& frameClock()                    { return clock; }
    Views& views()                              { return allViews; }
    LayoutHost& layoutHost()                    { return host; }
    ViewWindows& viewWindows()                  { return ownWindows; }
    ArrangementView& song()                     { return *arrangement; }
    LibraryView* library() const                { return static_cast<LibraryView*> (allViews.pane (View::library)); }       // null without one, as are the next two
    ProposalsView* proposals() const            { return static_cast<ProposalsView*> (allViews.pane (View::proposals)); }
    HistoryView* history() const                { return static_cast<HistoryView*> (allViews.pane (View::history)); }
    void perform (Action);
    void say (const juce::String& message, bool isProblem)      { hints.say (message, isProblem); }
    void hint (const juce::String& text, bool isProblem) override       { hints.say (text, isProblem); }
    void pick (const PickerRequest&) override;
    Picker* picker() const                      { return openPicker.get(); }        // null while it is closed
    void dragOperationStarted (const SourceDetails&) override;
    void dragOperationEnded (const SourceDetails&) override;

    TypingKeys& typingKeys()                    { return typing; }
    Review* currentReview()                     { return review.get(); }

    /** A question that can wait, in a bar above the views. */
    NoticeBar& question()                       { return questionBar; }

    void paint (juce::Graphics& g) override     { g.fillAll (color::ground); }
    void resized() override;

    /** A new song begins with a beat, so its steps come to the front, unless the editors are folded away. */
    void beginNew();

    /** Gives the keyboard to the pane of this window that had it last. */
    void takeFocus();
    View focused() const                                { return lastFocused.front(); }
    bool keyPressed (const juce::KeyPress&) override;
    void modifierKeysChanged (const juce::ModifierKeys&) override       { hints.refresh(); }

    juce::ApplicationCommandTarget* getNextCommandTarget() override     { return nullptr; }
    void getAllCommands (juce::Array<juce::CommandID>&) override;
    void getCommandInfo (juce::CommandID, juce::ApplicationCommandInfo&) override;
    bool perform (const InvocationInfo&) override;

private:
    FrameClock::Window window { *this };
    FrameClock& clock { window.frames() };
    Workspace workspace;
    Host app;
    juce::ApplicationCommandManager commands;
    Menus menus { commands };

    TypingKeys typing { workspace.recording };

    juce::MenuBarComponent menuBar;
    LogoButton logo { [this] { return menus.menuOf ({ Action::about, Action::none, Action::settings, Action::showShortcuts, Action::none, Action::openDemo, Action::soundCredits }); } };
    TransportBar transportBar;
    NoticeBar deviceBar, questionBar, loudBar;
    HintBar hints { *this };
    PatternActions patternActions { workspace };
    std::unique_ptr<Review> review;

    Layouts ownLayouts;                                 // for when the application has none
    Views allViews;                                     // after what the panes use
    LayoutHost host { allViews, clock };
    ViewWindows ownWindows;
    ArrangementView* arrangement;
    std::unique_ptr<Picker> openPicker, closedPicker;
    std::optional<FloatingWindow::Aside> aside;         // as long as the picker is open
    std::vector<View> lastFocused;                      // the one with the keyboard, and those before it
    View lastEditor = View::steps;
    int editedTrack = 0, editedPattern = 0;
    std::map<int, View> editorOf;                       // of tracks that were opened in the other one than usual: Steps or Notes

    int proposalsSeen = 0, waitingSeen = 0, revisionSeen = 0;
    double lastStatus = -10.0;

    bool mayWarnOfPeaks = true;                         // until the user has said that it's fine
    double lastPeakCheck = -10.0;

    /** Offers a limiter when the song is louder than the output can play. */
    void checkPeaks (double seconds);

    void addViews();
    Pane& focusedPane() const                           { return *allViews.pane (focused()); }
    void focus (View);
    void show (View);
    void go (const Destination&, bool toFront);
    void closePicker();
    void placed (const LibraryItems&) override;
    void toggle (View, bool shouldClose);
    void toggleMaximized (View);
    void toggleEditors();
    void toggleWindow (View);
    View neighborOf (View, int by) const;
    bool stepBackAnywhere();
    void viewsChanged (bool) override;
    void viewTitleChanged (View v) override             { ownWindows.updateTitle (v); }
    void paneClicked (Pane&) override;
    std::function<void (juce::File)> folderReceiver() override;
    std::function<void (juce::File)> projectReceiver() override         { return app.openProject; }

    /** Something is in the hand: notes, a value, a view or an edge between views. */
    bool isBusy() const                                 { return workspace.session.isInGesture() || host.isBusy(); }
    bool canPerform (Action) const;
    bool performTransport (Action);
    bool performView (Action);
    bool performTrack (Action);
    bool performReview (Action);
    void addToMenu (juce::PopupMenu&, const juce::String& name);
    void reviewChanged() override;
    void showAdded (const commands::Step&);
    void targetChanged() override;
    void sceneChanged (int) override            { hints.lookAgain(); ownWindows.lookAgain(); }
    void pluginsChanged() override              { hints.setProgress (pluginStatus (workspace)); }
    void showPaceMenu();
    void loopSelection();
    static int repeatedLength (Action);
    void frame (double seconds) override;
};
}
