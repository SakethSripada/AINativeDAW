#include "PluginWindow.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr int smallestWidth = 220;
}

std::unique_ptr<juce::Component> PluginWindow::create (te::Plugin& plugin)
{
    auto editor = plugin.createEditor();
    if (editor == nullptr) return nullptr;
    return std::unique_ptr<juce::Component> (new PluginWindow (plugin, std::move (editor)));
}

PluginWindow::PluginWindow (te::Plugin& p, std::unique_ptr<te::Plugin::EditorComponent> e) : FloatingWindow (p), editor (std::move (e))
{
    addAndMakeVisible (closeButton);
    closeButton.setIconSize (12.0f);
    closeButton.setWantsKeyboardFocus (false);
    closeButton.onClick = [this] { close(); };
    addAndMakeVisible (*editor);
    fitToEditor();
    open();
}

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

void PluginWindow::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    drawRaised (g, getLocalBounds().removeFromTop (headerHeight).toFloat(), shade::header, 0.0f, noCorners);
    g.setColour (color::text);
    drawText (g, getName(), TextStyle::strong, getLocalBounds().removeFromTop (headerHeight).withTrimmedLeft (10).withRight (closeButton.getX()));
}
}
