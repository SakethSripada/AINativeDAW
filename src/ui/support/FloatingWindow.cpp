#include "FloatingWindow.h"

namespace daw::ui
{
namespace
{
/** A window manager on Linux can't be told later, and JUCE would replace the window that a
    plugin draws in. There it stays above everything for as long as it is open. */
bool canChangeWhatIsOnTop()                 { return (juce::SystemStats::getOperatingSystemType() & juce::SystemStats::Linux) == 0; }

constexpr int step = 28;                    // enough to see the header of the window below

/** The topmost last, with those that are aside. */
std::vector<FloatingWindow*> openWindows()
{
    std::vector<FloatingWindow*> list;
    const auto& desktop = juce::Desktop::getInstance();
    for (int i = 0; i < desktop.getNumComponents(); ++i)
        if (auto* w = dynamic_cast<FloatingWindow*> (desktop.getComponent (i))) list.push_back (w);
    return list;
}
}

FloatingWindow::Aside::Aside()              { for (auto* w : openWindows()) if (w->isVisible()) { windows.emplace_back (w); w->setVisible (false); } }
FloatingWindow::Aside::~Aside()             { for (auto& w : windows) if (w != nullptr) w->setVisible (true); }

FloatingWindow::FloatingWindow (te::Plugin& p) : TopLevelWindow (p.getName(), false), plugin (p)
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    setAlwaysOnTop (true);
}

FloatingWindow::~FloatingWindow()           { window.frames().remove (*this); }

void FloatingWindow::open()
{
    const bool isNew = ! plugin.windowState->lastWindowBounds;
    setTopLeftPosition (plugin.windowState->choosePositionForPluginWindow());
    keepOnScreen();
    for (int i = 0; isNew && i < 20 && isOverAnother(); ++i) { setTopLeftPosition (getPosition().translated (step, step)); keepOnScreen(); }
    isPlaced = true;
    addToDesktop();
    window.frames().add (*this);
}

/** So close to where another one is that its header can't be seen. */
bool FloatingWindow::isOverAnother() const
{
    const auto others = openWindows();
    return std::any_of (others.begin(), others.end(), [this] (auto* w) { return w != this && w->getPosition().getDistanceFrom (getPosition()) < step; });
}

void FloatingWindow::keepOnScreen()
{
    if (const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getBounds()))
        setTopLeftPosition (getBounds().constrainedWithin (display->userBounds.getSmallestIntegerContainer()).getPosition());
}

void FloatingWindow::close()
{
    juce::MessageManager::callAsync ([safe = SafePointer (this)] { if (safe != nullptr) safe->plugin.windowState->closeWindowExplicitly(); });
}

void FloatingWindow::moved()
{
    TopLevelWindow::moved();
    if (isPlaced) plugin.windowState->lastWindowBounds = getBounds();
}

bool FloatingWindow::keyPressed (const juce::KeyPress& key)
{
    if (key != juce::KeyPress::escapeKey) return false;
    close();
    return true;
}

void FloatingWindow::mouseDown (const juce::MouseEvent& e)      { dragger.startDraggingComponent (this, e); }
void FloatingWindow::mouseDrag (const juce::MouseEvent& e)      { dragger.dragComponent (this, e, nullptr); }

void FloatingWindow::frame (double seconds)
{
    refresh();
    if (! canChangeWhatIsOnTop() || std::abs (seconds - lastLook) < 0.25) return;
    lastLook = seconds;
    setAlwaysOnTop (juce::Process::isForegroundProcess());
}
}
