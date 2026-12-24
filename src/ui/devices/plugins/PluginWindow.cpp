#include "PluginWindow.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr int smallestWidth = 220, footerHeight = 14;

/** A window manager on Linux can't be told later, and JUCE would replace the window that the
    plugin draws in. There it stays above everything for as long as it is open. */
bool canChangeWhatIsOnTop()                 { return (juce::SystemStats::getOperatingSystemType() & juce::SystemStats::Linux) == 0; }
}

std::unique_ptr<juce::Component> PluginWindow::create (te::Plugin& plugin, commands::Session* session, juce::KeyListener* keys)
{
    auto editor = plugin.createEditor();
    if (editor == nullptr) return nullptr;
    return std::unique_ptr<juce::Component> (new PluginWindow (plugin, std::move (editor), session, keys));
}

PluginWindow::PluginWindow (te::Plugin& p, std::unique_ptr<te::Plugin::EditorComponent> e, commands::Session* session, juce::KeyListener* k)
    : TopLevelWindow (p.getName(), false), plugin (p), editor (std::move (e)), keys (k)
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

    // The plugin's view takes every key that reaches it, so ours are asked before it.
    if (keys != nullptr) { addKeyListener (keys); for (auto* child : editor->getChildren()) child->addKeyListener (keys); }

    if (editor->isEditorResizable())
    {
        corner = std::make_unique<juce::ResizableCornerComponent> (this, &limits);
        addAndMakeVisible (*corner);
    }

    fitToEditor();

    const auto wanted = getLocalBounds().withPosition (plugin.windowState->choosePositionForPluginWindow());
    const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect (wanted);
    setBounds (display != nullptr ? wanted.constrainedWithin (display->userBounds.getSmallestIntegerContainer()) : wanted);
    isPlaced = true;
    addToDesktop();
    if (canChangeWhatIsOnTop()) window.frames().add (*this);
    if (auto* external = dynamic_cast<te::ExternalPlugin*> (&plugin); external != nullptr && session != nullptr) edits = std::make_unique<PluginEdits> (*session, *external);
}

PluginWindow::~PluginWindow()
{
    window.frames().remove (*this);
    edits.reset();
    if (keys != nullptr) { removeKeyListener (keys); for (auto* child : editor->getChildren()) child->removeKeyListener (keys); }
    editor.reset();
}

void PluginWindow::close()
{
    if (edits != nullptr) edits->finish();
    plugin.windowState->closeWindowExplicitly();
}

void PluginWindow::fitToEditor()
{
    setSize (juce::jmax (smallestWidth, editor->getWidth()), headerHeight + editor->getHeight() + (corner != nullptr ? footerHeight : 0));
}

void PluginWindow::Limits::checkBounds (juce::Rectangle<int>& bounds, const juce::Rectangle<int>& old, const juce::Rectangle<int>& screens, bool isTop, bool isLeft, bool isBottom, bool isRight)
{
    auto inside = juce::Rectangle<int> (juce::jmax (smallestWidth, bounds.getWidth()), juce::jmax (40, bounds.getHeight() - headerHeight - footerHeight));
    if (auto* its = window.editor->getBoundsConstrainer()) its->checkBounds (inside, window.editor->getLocalBounds(), screens, isTop, isLeft, isBottom, isRight);
    juce::ignoreUnused (old);
    bounds.setSize (juce::jmax (smallestWidth, inside.getWidth()), inside.getHeight() + headerHeight + footerHeight);
}

void PluginWindow::childBoundsChanged (juce::Component* child)
{
    if (child == editor.get()) fitToEditor();
}

void PluginWindow::resized()
{
    closeButton.setBounds (getLocalBounds().removeFromTop (headerHeight).removeFromRight (headerHeight).reduced (2));

    if (corner != nullptr)
    {
        corner->setBounds (getLocalBounds().removeFromBottom (footerHeight).removeFromRight (footerHeight));
        if (corner->isMouseButtonDown()) return editor->setBounds (getLocalBounds().withTrimmedTop (headerHeight).withTrimmedBottom (footerHeight));
    }

    editor->setTopLeftPosition ((getWidth() - editor->getWidth()) / 2, headerHeight);
}

void PluginWindow::moved()
{
    TopLevelWindow::moved();
    if (isPlaced) plugin.windowState->lastWindowBounds = getBounds();
}

void PluginWindow::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    drawRaised (g, getLocalBounds().removeFromTop (headerHeight).toFloat(), shade::header, 0.0f, noCorners);
    g.setColour (color::text);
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
