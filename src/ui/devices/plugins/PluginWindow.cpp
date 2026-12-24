#include "PluginWindow.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr int smallestWidth = 220, footerHeight = 14;
}

std::unique_ptr<juce::Component> PluginWindow::create (te::Plugin& plugin, commands::Session* session, juce::KeyListener* keys)
{
    auto editor = plugin.createEditor();
    if (editor == nullptr) return nullptr;
    return std::unique_ptr<juce::Component> (new PluginWindow (plugin, std::move (editor), session, keys));
}

PluginWindow::PluginWindow (te::Plugin& p, std::unique_ptr<te::Plugin::EditorComponent> e, commands::Session* session, juce::KeyListener* k)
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
    open();
    if (auto* external = dynamic_cast<te::ExternalPlugin*> (&plugin); external != nullptr && session != nullptr) edits = std::make_unique<PluginEdits> (*session, *external);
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
    drawText (g, getName(), TextStyle::strong, getLocalBounds().removeFromTop (headerHeight).withTrimmedLeft (10).withRight (closeButton.getX()));
}
}
