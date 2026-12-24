#pragma once

#include "engine/AudioDevice.h"
#include "ui/arrangement/ArrangementView.h"
#include "ui/library/LibraryView.h"
#include "ui/library/DropGuide.h"
#include "ui/devices/DevicesView.h"
#include "ui/mixer/MixerView.h"
#include "ui/notes/NotesView.h"
#include "ui/review/ReviewPanel.h"
#include "ui/shell/Dock.h"
#include "ui/shell/HintBar.h"
#include "ui/shell/Menus.h"
#include "ui/shell/NoticeBar.h"
#include "ui/shell/TransportBar.h"
#include "ui/shell/TypingKeys.h"
#include "ui/steps/StepsView.h"
#include "ui/support/WindowServices.h"

namespace daw::ui
{
class Picker;

/** Everything in the main window for one open project. It decides which pane has the keyboard
    and sends every action, from a key, menu or button, to whoever performs it. */
class MainView final : public juce::Component, public juce::ApplicationCommandTarget, public juce::DragAndDropContainer,
                       public juce::DragAndDropTarget, public juce::FileDragAndDropTarget, private FrameClock::Client, private Review::Listener,
                       private Hints::Listener, public WindowServices
{
public:
    /** What only the application can do. */
    struct Host
    {
        std::function<void (Action)> perform;               // new, open, save, save as, export, audio settings, quit
        std::function<AudioDeviceStatus()> audioStatus;
        std::function<std::optional<float>()> exportProgress;
        ai::Proposals* proposals = nullptr;                 // must outlive the view
        std::optional<LibraryView::Host> browser;           // without it there is no library, and nothing to choose from
        juce::String learnedHints;                          // of earlier sessions
        std::function<void (const juce::String&)> hintsLearned;
    };

    MainView (commands::Session&, Transport&, Host);
    ~MainView() override;

    Workspace& state()                          { return workspace; }
    FrameClock& frameClock()                    { return clock; }
    Dock& editors()                             { return dock; }
    ArrangementView& song()                     { return arrangement; }
    LibraryView* browser() const                { return browserView.get(); }
    void perform (Action);
    void say (const juce::String& message, bool isProblem)      { hints.say (message, isProblem); }

    /** Null without a list of proposals. */
    ReviewPanel* reviewPanel()                  { return panel.get(); }
    TypingKeys& typingKeys()                    { return typing; }
    Review* currentReview()                     { return review.get(); }

    /** A question that can wait, in a bar above the arrangement. */
    NoticeBar& question()                       { return questionBar; }

    void paint (juce::Graphics& g) override     { g.fillAll (color::ground); }
    void resized() override;

    /** Gives the keyboard to the pane that had it last. */
    void takeFocus()                                    { focus (focused); }
    bool keyPressed (const juce::KeyPress&) override;
    void modifierKeysChanged (const juce::ModifierKeys&) override       { hints.refresh(); }

    juce::ApplicationCommandTarget* getNextCommandTarget() override     { return nullptr; }
    void getAllCommands (juce::Array<juce::CommandID>&) override;
    void getCommandInfo (juce::CommandID, juce::ApplicationCommandInfo&) override;
    bool perform (const InvocationInfo&) override;

    void startDrag (const juce::var&, juce::Component&, const juce::ScaledImage&) override;
    bool isCarrying() const override                            { return isDragAndDropActive(); }
    void hint (const juce::String& text, bool isProblem) override       { hints.say (text, isProblem); }
    void prompt (std::unique_ptr<juce::Component>, juce::Rectangle<int>) override;
    void pick (const PickerRequest&) override;
    const DropGuide& guide() const                              { return dropGuide; }
    Picker* picker() const                                      { return openPicker.get(); }        // null while it is closed

    // Things from the browser, and files from outside. The views in the window say what they do with them.
    bool isInterestedInDragSource (const SourceDetails& d) override     { return DraggedItems::in (d.description) != nullptr; }
    void itemDragMove (const SourceDetails& d) override                 { dropGuide.move (d.localPosition, *DraggedItems::in (d.description)); }
    void itemDragExit (const SourceDetails&) override                   { dropGuide.end(); }
    void itemDropped (const SourceDetails&) override;
    void dragOperationStarted (const SourceDetails&) override;
    void dragOperationEnded (const SourceDetails&) override;
    bool shouldDrawDragImageWhenOver() override                         { return true; }
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override               { dropGuide.end(); }
    void filesDropped (const juce::StringArray&, int x, int y) override;

private:
    /** The gap between two sheets, dragged to give one of them more room. */
    struct Splitter final : public juce::Component, public HintSource
    {
        /** The direction is 1 if the size grows to the right or downward, and -1 if the other way. */
        Splitter (const juce::String& n, bool upright, int d, int usualSize, std::function<int()> g, std::function<void (int)> s)
            : name (n), isUpright (upright), direction (d), usual (usualSize), get (std::move (g)), set (std::move (s))
        {
            setMouseCursor (isUpright ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::UpDownResizeCursor);
            setOpaque (true);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (color::ground);
            if (! isMouseOverOrDragging()) return;
            const auto handle = getLocalBounds().withSizeKeepingCentre (isUpright ? 3 : 40, isUpright ? 40 : 3);
            drawPill (g, handle.toFloat(), isMouseButtonDown() ? color::on : color::outlineHover);
        }

        void mouseEnter (const juce::MouseEvent&) override      { repaint(); }
        void mouseExit (const juce::MouseEvent&) override       { repaint(); }
        void mouseDown (const juce::MouseEvent&) override       { before = get(); repaint(); }
        void mouseUp (const juce::MouseEvent&) override         { repaint(); }
        void mouseDrag (const juce::MouseEvent& e) override     { set (before + direction * (isUpright ? e.getDistanceFromDragStartX() : e.getDistanceFromDragStartY())); }
        void mouseDoubleClick (const juce::MouseEvent&) override    { set (usual); }
        Hint hintAt (juce::Point<int>, juce::ModifierKeys) override { return { name, { { "Drag", "Change" }, { "Double click", "Usual size" } } }; }

        const juce::String name;
        const bool isUpright;
        const int direction, usual;
        std::function<int()> get;
        std::function<void (int)> set;
        int before = 0;
    };

    /** Rounds the corners of the sheets, which their opaque contents fill squarely. It lies over
        them but below tooltips and whatever is dragged. */
    struct SheetCorners final : public juce::Component
    {
        explicit SheetCorners (std::function<std::vector<juce::Component*>()> s) : sheets (std::move (s)) { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics& g) override     { for (auto* sheet : sheets()) if (sheet != nullptr && sheet->isVisible()) drawSheetCorners (g, sheet->getBounds()); }
        std::function<std::vector<juce::Component*>()> sheets;
    };

    /** Gives the keyboard to the pane that is clicked, wherever in it the click lands. */
    struct FocusWatcher final : public juce::MouseListener
    {
        explicit FocusWatcher (MainView& v) : view (v) {}
        void mouseDown (const juce::MouseEvent&) override;
        MainView& view;
    };

    FrameClock::Window window { *this };
    FrameClock& clock { window.frames() };
    Workspace workspace;
    Host host;
    juce::ApplicationCommandManager commands;
    Menus menus { commands };

    TypingKeys typing { workspace.recording };

    juce::MenuBarComponent menuBar;
    TransportBar transportBar;
    NoticeBar deviceBar, questionBar;
    ArrangementView arrangement;
    Splitter splitter { "Editor height", false, -1, Dock::usual, [this] { return dockHeight; }, [this] (int h) { setDockHeight (h); } };
    Dock dock;
    HintBar hints { *this };
    PointerReadout playTip;                             // the hint at the button that plays
    juce::TooltipWindow tooltips { this, 500 };
    FocusWatcher focusWatcher { *this };
    PatternActions patternActions { workspace };
    std::unique_ptr<LibraryView> browserView;
    Splitter browserEdge { "Library width", true, 1, LibraryView::usualWidth, [this] { return host.browser->state.width; }, [this] (int w) { setBrowserWidth (w); } };
    bool isBrowserOverNarrow = false;                   // opened although the window has little room for it
    std::unique_ptr<Picker> openPicker, closedPicker;
    DropGuide dropGuide;
    std::unique_ptr<Review> review;
    std::unique_ptr<ReviewPanel> panel;                 // after the review
    SheetCorners corners { [this] { return std::vector<juce::Component*> { &arrangement, &dock, browserView.get(), panel.get(), &deviceBar, &questionBar }; } };
    int proposalsSeen = 0, revisionSeen = 0;

    Pane* focused = &arrangement;
    int dockHeight = Dock::usual;
    double lastStatus = -10.0;

    void focus (Pane*);
    void setDockHeight (int);
    void setBrowserWidth (int);
    void addBrowser();
    void closePicker();
    void showBrowser (bool shouldShow);
    bool isBrowserShown() const;
    void dockChanged();
    void showEditor (Editor, bool shouldMaximize);
    bool canPerform (Action) const;
    bool performTransport (Action);
    bool performView (Action);
    bool performTrack (Action);
    bool performReview (Action);
    void showPanel (bool);
    void reviewChanged() override;
    void hintChanged() override;
    void showPaceMenu();
    void loopSelection();
    static int repeatedLength (Action);
    void renameTrack (int track);
    void frame (double seconds) override;
};
}
