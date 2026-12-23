#pragma once

#include "engine/AudioDevice.h"
#include "ui/arrangement/ArrangementView.h"
#include "ui/notes/NotesView.h"
#include "ui/review/ReviewPanel.h"
#include "ui/shell/Dock.h"
#include "ui/shell/HintBar.h"
#include "ui/shell/Menus.h"
#include "ui/shell/NoticeBar.h"
#include "ui/shell/TransportBar.h"
#include "ui/shell/TypingKeys.h"
#include "ui/steps/StepsView.h"

namespace daw::ui
{
/** Everything in the main window for one open project. It decides which pane has the keyboard
    and sends every action, from a key, menu or button, to whoever performs it. */
class MainView final : public juce::Component, public juce::ApplicationCommandTarget, private FrameClock::Client, private Review::Listener
{
public:
    /** What only the application can do. */
    struct Host
    {
        std::function<void (Action)> perform;               // new, open, save, save as, export, audio settings, quit
        std::function<AudioDeviceStatus()> audioStatus;
        std::function<std::optional<float>()> exportProgress;
        ai::Proposals* proposals = nullptr;                 // must outlive the view
    };

    MainView (commands::Session&, Transport&, Host);
    ~MainView() override;

    Workspace& state()                          { return workspace; }
    FrameClock& frameClock()                    { return clock; }
    Dock& editors()                             { return dock; }
    ArrangementView& song()                     { return arrangement; }
    void perform (Action);
    void say (const juce::String& message, bool isProblem)      { hints.say (message, isProblem); }

    /** Null without a list of proposals. */
    ReviewPanel* reviewPanel()                  { return panel.get(); }
    TypingKeys& typingKeys()                    { return typing; }
    Review* currentReview()                     { return review.get(); }

    /** A question that can wait, in a bar above the arrangement. */
    NoticeBar& question()                       { return questionBar; }

    void paint (juce::Graphics& g) override     { g.fillAll (colour::edge); }
    void resized() override;

    /** Gives the keyboard to the pane that had it last. */
    void takeFocus()                                    { focus (focused); }
    bool keyPressed (const juce::KeyPress&) override;
    void modifierKeysChanged (const juce::ModifierKeys&) override       { hints.refresh(); }

    juce::ApplicationCommandTarget* getNextCommandTarget() override     { return nullptr; }
    void getAllCommands (juce::Array<juce::CommandID>&) override;
    void getCommandInfo (juce::CommandID, juce::ApplicationCommandInfo&) override;
    bool perform (const InvocationInfo&) override;

private:
    /** The bar between the arrangement and the dock. */
    struct Splitter final : public juce::Component, public HintSource
    {
        explicit Splitter (MainView& v) : view (v)              { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); setOpaque (true); }
        void paint (juce::Graphics& g) override                 { g.fillAll (isMouseOverOrDragging() ? colour::outline : colour::edge); }
        void mouseEnter (const juce::MouseEvent&) override      { repaint(); }
        void mouseExit (const juce::MouseEvent&) override       { repaint(); }
        void mouseDown (const juce::MouseEvent&) override       { before = view.dockHeight; }
        void mouseDrag (const juce::MouseEvent& e) override     { view.setDockHeight (before - e.getDistanceFromDragStartY()); }
        void mouseDoubleClick (const juce::MouseEvent&) override    { view.setDockHeight (Dock::usual); }
        Hint hintAt (juce::Point<int>, juce::ModifierKeys) override { return { "Editor height", { { "Drag", "Change" }, { "Double click", "Usual height" } } }; }

        MainView& view;
        int before = 0;
    };

    /** Gives the keyboard to the pane that is clicked, wherever in it the click lands. */
    struct FocusWatcher final : public juce::MouseListener
    {
        explicit FocusWatcher (MainView& v) : view (v) {}
        void mouseDown (const juce::MouseEvent&) override;
        MainView& view;
    };

    FrameClock clock { *this };
    Workspace workspace;
    Host host;
    juce::ApplicationCommandManager commands;
    Menus menus { commands };

    TypingKeys typing { workspace.recording };

    juce::MenuBarComponent menuBar;
    TransportBar transportBar;
    NoticeBar deviceBar { NoticeBar::Tone::problem }, questionBar { NoticeBar::Tone::question };
    ArrangementView arrangement;
    Splitter splitter { *this };
    Dock dock;
    HintBar hints { *this };
    juce::TooltipWindow tooltips { this, 500 };
    FocusWatcher focusWatcher { *this };
    PatternActions patternActions { workspace };
    std::unique_ptr<Review> review;
    std::unique_ptr<ReviewPanel> panel;                 // after the review
    int proposalsSeen = 0, revisionSeen = 0;

    Pane* focused = &arrangement;
    int dockHeight = Dock::usual;
    double lastStatus = -10.0;

    void focus (Pane*);
    void setDockHeight (int);
    void dockChanged();
    void showEditor (Editor, bool shouldMaximise);
    bool canPerform (Action) const;
    bool performTransport (Action);
    bool performView (Action);
    bool performTrack (Action);
    bool performReview (Action);
    void reviewChanged() override;
    void loopSelection();
    void renameTrack (int track);
    void frame (double seconds) override;
};
}
