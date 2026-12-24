#include "PluginWindow.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr int smallestWidth = 220, footerHeight = 14;
}

std::unique_ptr<juce::Component> PluginWindow::create (te::Plugin& plugin, Workspace* workspace, juce::KeyListener* keys)
{
    auto editor = plugin.createEditor();
    if (editor == nullptr) return nullptr;
    return std::unique_ptr<juce::Component> (new PluginWindow (plugin, std::move (editor), workspace, keys));
}

PluginWindow::PluginWindow (te::Plugin& p, std::unique_ptr<te::Plugin::EditorComponent> e, Workspace* workspace, juce::KeyListener* k)
    : FloatingWindow (p), editor (std::move (e)), keys (k)
{
    addAndMakeVisible (closeButton);
    closeButton.setIconSize (12.0f);
    closeButton.setWantsKeyboardFocus (false);
    closeButton.onClick = [this] { close(); };
    addAndMakeVisible (*editor);

    // The plugin's view takes every key that reaches it, so ours are asked before it.
    if (keys != nullptr) { addKeyListener (keys); for (auto* child : editor->getChildren()) child->addKeyListener (keys); }

    if (editor->isEditorResizable())
    {
        corner = std::make_unique<juce::ResizableCornerComponent> (this, &limits);
        addAndMakeVisible (*corner);
    }

    fitToEditor();
    refresh();
    open();
    if (auto* external = dynamic_cast<te::ExternalPlugin*> (&plugin); external != nullptr && workspace != nullptr) edits = std::make_unique<PluginEdits> (*workspace, *external);
}

PluginWindow::~PluginWindow()
{
    edits.reset();
    if (keys != nullptr) { removeKeyListener (keys); for (auto* child : editor->getChildren()) child->removeKeyListener (keys); }
    editor.reset();
}

void PluginWindow::close()
{
    if (edits != nullptr) edits->finish();
    FloatingWindow::close();
}

/** Several tracks can have the same plugin, so the header says which one this is on, also after that got another name. */
void PluginWindow::refresh()
{
    auto* owner = plugin.getOwnerTrack();
    const auto now = owner != nullptr && owner->getName() != plugin.getName() ? owner->getName() : juce::String();
    if (now == track) return;
    track = now;
    setName (track.isEmpty() ? plugin.getName() : plugin.getName() + " - " + track);
    repaint();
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

void PluginWindow::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    drawRaised (g, getLocalBounds().removeFromTop (headerHeight).toFloat(), shade::header, 0.0f, noCorners);
    g.setColour (color::text);
    auto header = getLocalBounds().removeFromTop (headerHeight).withTrimmedLeft (10).withRight (closeButton.getX());
    drawText (g, plugin.getName(), TextStyle::strong, header);
    g.setColour (color::text2);
    drawText (g, track, TextStyle::small, header.withTrimmedLeft (juce::roundToInt (textWidth (plugin.getName(), TextStyle::strong)) + 10));
}
}
