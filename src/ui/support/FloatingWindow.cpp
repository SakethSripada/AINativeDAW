#include "FloatingWindow.h"

namespace daw::ui
{
namespace
{
/** A window manager on Linux can't be told later, and JUCE would replace the window that a
    plugin draws in. There it stays above everything for as long as it is open. */
bool canChangeWhatIsOnTop()                 { return (juce::SystemStats::getOperatingSystemType() & juce::SystemStats::Linux) == 0; }
}

FloatingWindow::FloatingWindow (te::Plugin& p) : TopLevelWindow (p.getName(), false), plugin (p)
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    setAlwaysOnTop (true);
}

FloatingWindow::~FloatingWindow()           { window.frames().remove (*this); }

void FloatingWindow::open()
{
    setTopLeftPosition (plugin.windowState->choosePositionForPluginWindow());
    keepOnScreen();
    isPlaced = true;
    addToDesktop();
    window.frames().add (*this);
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
