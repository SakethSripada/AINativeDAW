#pragma once

#include "ui/controls/Button.h"
#include "ui/support/FloatingWindow.h"

namespace daw::ui
{
/** A third-party plugin's own interface under a header of ours. */
class PluginWindow final : public FloatingWindow
{
public:
    static constexpr int headerHeight = 26;

    /** Null if the plugin has no interface of its own. */
    static std::unique_ptr<juce::Component> create (te::Plugin&);

    void paint (juce::Graphics&) override;
    void resized() override;
    void childBoundsChanged (juce::Component*) override;

private:
    PluginWindow (te::Plugin&, std::unique_ptr<te::Plugin::EditorComponent>);

    std::unique_ptr<te::Plugin::EditorComponent> editor;
    Button closeButton { "Close window", Icon::cross };

    void fitToEditor();
};
}
