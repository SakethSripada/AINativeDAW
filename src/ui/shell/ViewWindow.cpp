#include "ViewWindow.h"
#include "ui/controls/Button.h"

namespace daw::ui
{
/** The view below a row with its caption, and the hint bar. */
class ViewWindow::Content final : public WindowRoot
{
public:
    Content (Views& v, View which, const ViewWindowHost& h) : views (v), view (which), host (h), pane (*v.pane (which))
    {
        dock.setTooltip ("Dock\t" + shortcutText (Action::ownWindow));
        dock.onClick = [this] { views.dock (view); };
        dropGuide.onDrop = host.onDrop;
        dropGuide.onProblem = host.onProblem;
        for (auto* k : host.keys) addKeyListener (k);
        for (auto* c : std::initializer_list<juce::Component*> { &dock, &hints, &pane }) addAndMakeVisible (c);
        pane.onCaptionChanged = [this] { repaint (row()); };
    }

    ~Content() override                                 { for (auto* k : host.keys) removeKeyListener (k); }

    static constexpr int bars = size::header + size::hintBar;

    HintBar& hintBar()                                  { return hints; }
    void hint (const juce::String& text, bool isProblem) override       { hints.say (text, isProblem); }
    void pick (const PickerRequest& request) override                   { host.main.pick (request); }

    void resized() override
    {
        auto area = getLocalBounds();
        coverWithGuide();
        dock.setBounds (area.removeFromTop (size::header).withTrimmedRight (6).removeFromRight (24).withSizeKeepingCentre (24, size::controlHeight));
        hints.setBounds (area.removeFromBottom (size::hintBar));
        if (pane.getParentComponent() == this) pane.setBounds (area);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (color::panel);
        auto area = row().withTrimmedLeft (size::inset);
        g.setColour (color::text2);
        drawIcon (g, Views::iconOf (view), area.removeFromLeft (14).toFloat(), 14.0f);
        area.removeFromLeft (8);

        const auto caption = pane.caption();
        g.setColour (color::text);
        const auto name = caption ? caption->name : views.title (view);
        drawText (g, name, TextStyle::strong, area.removeFromLeft (juce::jmin (area.getWidth(), juce::roundToInt (textWidth (name, TextStyle::strong)) + 12)));
        if (! caption) return;
        g.setColour (color::text2);
        drawText (g, caption->detail, TextStyle::body, area);
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key != juce::KeyPress::escapeKey) return false;
        pane.stepBack();
        return true;
    }

    void modifierKeysChanged (const juce::ModifierKeys&) override       { hints.refresh(); }

private:
    Views& views;
    const View view;
    const ViewWindowHost& host;
    Pane& pane;
    Button dock { "Dock", Icon::panelBottom };
    HintBar hints { *this };

    juce::Rectangle<int> row() const                    { return getLocalBounds().removeFromTop (size::header).withTrimmedRight (36); }
    void paneClicked (Pane&) override                   { host.focused (view); }
    void placed (const LibraryItems& items) override    { host.placed (items); }
};

//==============================================================================
ViewWindow::ViewWindow (Views& v, View which, const ViewWindowHost& h)
    : DocumentWindow (v.title (which), color::panel, DocumentWindow::allButtons, false), view (which), views (v), host (h), content (new Content (v, which, h))
{
    const auto& info = layout::infoOf (view);
    const auto docked = v.pane (view)->getLocalBounds();        // before it takes the size of the window
    setUsingNativeTitleBar (true);
    setContentOwned (content, false);
    setResizable (true, false);
    setResizeLimits (info.smallestWidth, info.smallestHeight + Content::bars, 16000, 16000);

    if (const auto bounds = views.windowBounds (view); ! bounds.isEmpty()) setBounds (bounds);
    else setSize (juce::jmax (docked.getWidth(), info.usualWidth), juce::jmax (docked.getHeight(), info.usualHeight) + Content::bars);
}

ViewWindow::~ViewWindow()           { clearContentComponent(); }

HintBar& ViewWindow::hintBar()      { return content->hintBar(); }

void ViewWindow::updateTitle()
{
    setName (views.title (view));
    content->repaint();
}

/** Where it was the last time, if that is still on a screen, and in front of the main window otherwise. */
void ViewWindow::show (juce::Rectangle<int> around)
{
    constexpr int frame = 30;                           // of the system, above the content
    auto area = getBounds();
    const auto& displays = juce::Desktop::getInstance().getDisplays();
    const bool isKept = ! views.windowBounds (view).isEmpty()
                     && std::any_of (displays.displays.begin(), displays.displays.end(), [&] (auto& d) { return d.userBounds.getSmallestIntegerContainer().contains (area.getX() + 40, area.getY() + 8); });
    if (! isKept) area = area.withCentre (around.getCentre());

    if (const auto* display = displays.getDisplayForRect (area))
    {
        const auto screen = display->userBounds.getSmallestIntegerContainer().withTrimmedTop (frame);
        area = area.withSize (juce::jmin (area.getWidth(), screen.getWidth()), juce::jmin (area.getHeight(), screen.getHeight()));
        if (! isKept) area = area.constrainedWithin (screen);
    }

    setBounds (area);
    addToDesktop();
    setVisible (true);
    isPlaced = true;
    keepPlace();
}

void ViewWindow::keepPlace()        { if (isPlaced && ! isFullScreen() && ! isMinimised()) views.setWindowBounds (view, getBounds()); }

void ViewWindow::moved()
{
    DocumentWindow::moved();
    keepPlace();
}

void ViewWindow::resized()
{
    DocumentWindow::resized();
    keepPlace();
}

//==============================================================================
ViewWindow* ViewWindows::of (View v) const
{
    for (auto& w : windows) if (w->view == v) return w.get();
    return nullptr;
}

void ViewWindows::update (juce::Component& main)
{
    for (std::size_t i = windows.size(); i-- > 0;)
    {
        if (views.isInWindow (windows[i]->view)) continue;
        windows[i]->setVisible (false);
        closed.push_back (std::move (windows[i]));
        windows.erase (windows.begin() + (std::ptrdiff_t) i);
        triggerAsyncUpdate();
    }

    for (int i = 0; i < numViews; ++i)
        if (const auto v = (View) i; views.isInWindow (v) && of (v) == nullptr) windows.push_back (std::make_unique<ViewWindow> (views, v, host));

    if (main.isShowing())
        for (auto& w : windows) if (! w->isOnDesktop()) w->show (main.getScreenBounds());
}

void ViewWindows::updateTitle (View v)              { if (auto* w = of (v)) w->updateTitle(); }

void ViewWindows::toFront (View v)
{
    auto* w = of (v);
    if (w == nullptr || ! w->isOnDesktop()) return;
    if (w->isMinimised()) w->setMinimised (false);
    if (! w->isActiveWindow()) w->toFront (true);
}

void ViewWindows::toggleMaximized (View v)          { if (auto* w = of (v); w != nullptr && w->isOnDesktop()) w->setFullScreen (! w->isFullScreen()); }
void ViewWindows::frame()                           { for (auto& w : windows) w->hintBar().frame(); }
void ViewWindows::lookAgain()                       { for (auto& w : windows) w->hintBar().lookAgain(); }

void ViewWindows::say (const juce::String& text, bool isProblem)
{
    for (auto& w : windows) if (w->isActiveWindow()) w->hintBar().say (text, isProblem);
}
}
