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

const juce::Component* mainWindow()
{
    const auto& desktop = juce::Desktop::getInstance();
    for (int i = desktop.getNumComponents(); --i >= 0;)
        if (auto* c = desktop.getComponent (i); dynamic_cast<juce::DocumentWindow*> (c) != nullptr && c->isVisible()) return c;
    return nullptr;
}
}

juce::Point<int> FloatingWindow::placeFor (juce::Point<int> size, juce::Rectangle<int> main, juce::Rectangle<int> screen, juce::Point<int> clicked)
{
    constexpr int gap = 32;
    const auto middle = juce::Rectangle<int> (size.x, size.y).withCentre (main.getCentre()).constrainedWithin (screen);
    if (! middle.expanded (gap).contains (clicked)) return middle.getPosition();

    std::optional<juce::Rectangle<int>> nearest;
    const auto distance = [&] (juce::Rectangle<int> r) { return r.getPosition().getDistanceFrom (middle.getPosition()); };
    for (const auto& beside : { middle.withBottomY (clicked.y - gap), middle.withY (clicked.y + gap), middle.withRightX (clicked.x - gap), middle.withX (clicked.x + gap) })
        if (screen.contains (beside) && (! nearest || distance (beside) < distance (*nearest))) nearest = beside;

    return nearest.value_or (middle).getPosition();
}

const juce::Displays::Display* FloatingWindow::screenFor (const te::Plugin& p)
{
    const auto& displays = juce::Desktop::getInstance().getDisplays();
    if (p.windowState->lastWindowBounds) return displays.getDisplayForRect (*p.windowState->lastWindowBounds);
    const auto* main = mainWindow();
    return main != nullptr ? displays.getDisplayForRect (main->getScreenBounds()) : displays.getPrimaryDisplay();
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
    if (! isNew) setTopLeftPosition (plugin.windowState->lastWindowBounds->getPosition());
    else if (const auto* screen = screenFor (plugin))
    {
        const auto area = screen->userBounds.getSmallestIntegerContainer();
        const auto* main = mainWindow();
        setTopLeftPosition (placeFor ({ getWidth(), getHeight() }, main != nullptr ? main->getScreenBounds() : area, area, juce::Desktop::getMousePosition()));
    }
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
