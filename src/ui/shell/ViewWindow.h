#pragma once

#include "ui/shell/HintBar.h"
#include "ui/shell/Views.h"
#include "ui/shell/WindowRoot.h"
#include "ui/support/FrameClock.h"

namespace daw::ui
{
/** What the windows of views share with the main one. */
struct ViewWindowHost
{
    WindowServices& main;
    std::function<void (View)> focused;                 // the view was clicked, or its window came to the front
    std::function<bool (const Drop&)> onDrop;
    std::function<void (const juce::String&)> onProblem;
    std::function<void (const LibraryItems&)> placed;
    std::vector<juce::KeyListener*> keys;               // the last one is asked first
};

/** A view in a window of its own, with the frame of the system. All shortcuts work in it as in the main one. */
class ViewWindow final : public juce::DocumentWindow
{
public:
    /** It comes to the screen with show(), so that it never appears before the main window. */
    ViewWindow (Views&, View, const ViewWindowHost&);
    ~ViewWindow() override;

    const View view;

    void show (juce::Rectangle<int> around);
    void updateTitle();
    HintBar& hintBar();

    void closeButtonPressed() override                  { views.close (view); }
    void focusGained (FocusChangeType) override         { host.focused (view); }
    void moved() override;
    void resized() override;

private:
    class Content;

    Views& views;
    const ViewWindowHost& host;
    Content* content;
    FrameClock::Window window { *this };
    bool isPlaced = false;

    void keepPlace();
};

/** Has a window for each view that the layout puts into one. */
class ViewWindows final : private juce::AsyncUpdater
{
public:
    ViewWindows (Views& v, ViewWindowHost h) : views (v), host (std::move (h)) {}

    /** Opens and closes windows until they are those of the layout. */
    void update (juce::Component& main);
    void updateTitle (View);
    void toFront (View);
    void toggleMaximized (View);

    ViewWindow* of (View) const;

    /** For the hint bar of each window. */
    void frame();
    void lookAgain();

    /** In the window that is in use, if it is one of these. */
    void say (const juce::String&, bool isProblem);

private:
    Views& views;
    const ViewWindowHost host;
    std::vector<std::unique_ptr<ViewWindow>> windows, closed;       // a closed one goes a moment later, since it may have been a click in it

    void handleAsyncUpdate() override                   { closed.clear(); }
};
}
