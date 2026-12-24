#include "PluginWindow.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr int smallestWidth = 220;

/** A window manager on Linux can't be told later, and JUCE would replace the window that the
    plugin draws in. There it stays above everything for as long as it is open. */
bool canChangeWhatIsOnTop()                 { return (juce::SystemStats::getOperatingSystemType() & juce::SystemStats::Linux) == 0; }
}

std::unique_ptr<juce::Component> PluginWindow::create (te::Plugin& plugin)
{
    auto editor = plugin.createEditor();
    if (editor == nullptr) return nullptr;
    return std::unique_ptr<juce::Component> (new PluginWindow (plugin, std::move (editor)));
}

PluginWindow::PluginWindow (te::Plugin& p, std::unique_ptr<te::Plugin::EditorComponent> e)
    : TopLevelWindow (p.getName(), false), plugin (p), editor (std::move (e))
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    setAlwaysOnTop (true);
    addAndMakeVisible (closeButton);
    closeButton.setIconSize (12.0f);
    closeButton.setWantsKeyboardFocus (false);

    // Closing deletes the button that was clicked.
    closeButton.onClick = [this] { juce::MessageManager::callAsync ([window = SafePointer (this)] { if (window != nullptr) window->close(); }); };

    addAndMakeVisible (*editor);
    fitToEditor();

    const auto wanted = getLocalBounds().withPosition (plugin.windowState->choosePositionForPluginWindow());
    const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect (wanted);
    setBounds (display != nullptr ? wanted.constrainedWithin (display->userBounds.getSmallestIntegerContainer()) : wanted);
    isPlaced = true;
    addToDesktop();
    if (canChangeWhatIsOnTop()) window.frames().add (*this);
}

PluginWindow::~PluginWindow()
{
    window.frames().remove (*this);
    editor.reset();
}

void PluginWindow::close()                  { plugin.windowState->closeWindowExplicitly(); }

void PluginWindow::fitToEditor()
{
    setSize (juce::jmax (smallestWidth, editor->getWidth()), headerHeight + editor->getHeight());
}

void PluginWindow::childBoundsChanged (juce::Component* child)
{
    if (child == editor.get()) fitToEditor();
}

void PluginWindow::resized()
{
    closeButton.setBounds (getLocalBounds().removeFromTop (headerHeight).removeFromRight (headerHeight).reduced (2));
    editor->setTopLeftPosition ((getWidth() - editor->getWidth()) / 2, headerHeight);
}

void PluginWindow::moved()
{
    TopLevelWindow::moved();
    if (isPlaced) plugin.windowState->lastWindowBounds = getBounds();
}

void PluginWindow::paint (juce::Graphics& g)
{
    g.fillAll (colour::panel);
    drawRaised (g, getLocalBounds().removeFromTop (headerHeight).toFloat(), shade::header, 0.0f, noCorners);
    g.setColour (colour::text);
    drawText (g, getName(), TextStyle::strong, getLocalBounds().removeFromTop (headerHeight).withTrimmedLeft (10).withRight (closeButton.getX()));
}

bool PluginWindow::keyPressed (const juce::KeyPress& key)
{
    if (key != juce::KeyPress::escapeKey) return false;
    juce::MessageManager::callAsync ([window = SafePointer (this)] { if (window != nullptr) window->close(); });
    return true;
}

void PluginWindow::mouseDown (const juce::MouseEvent& e)    { dragger.startDraggingComponent (this, e); }
void PluginWindow::mouseDrag (const juce::MouseEvent& e)    { dragger.dragComponent (this, e, nullptr); }

/** Above our main window, but not above other programs. */
void PluginWindow::frame (double seconds)
{
    if (std::abs (seconds - lastLook) < 0.25) return;
    lastLook = seconds;
    setAlwaysOnTop (juce::Process::isForegroundProcess());
}
}
