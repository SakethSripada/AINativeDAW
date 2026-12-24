#pragma once

#include "ui/controls/Button.h"
#include "ui/devices/plugins/PluginEdits.h"
#include "ui/support/FloatingWindow.h"

namespace daw::ui
{
/** A third-party plugin's own interface under a header of ours. */
class PluginWindow final : public FloatingWindow
{
public:
    static constexpr int headerHeight = 26;

    /** Null if the plugin has no interface of its own. With a workspace, what is done in the window can be undone. */
    static std::unique_ptr<juce::Component> create (te::Plugin&, Workspace* = nullptr, juce::KeyListener* = nullptr);

    ~PluginWindow() override;

    void close() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void childBoundsChanged (juce::Component*) override;

private:
    PluginWindow (te::Plugin&, std::unique_ptr<te::Plugin::EditorComponent>, Workspace*, juce::KeyListener*);

    /** Lets the plugin say which sizes it takes, while the edge is dragged. */
    struct Limits final : juce::ComponentBoundsConstrainer
    {
        explicit Limits (PluginWindow& w) : window (w) {}
        void checkBounds (juce::Rectangle<int>&, const juce::Rectangle<int>&, const juce::Rectangle<int>&, bool, bool, bool, bool) override;
        PluginWindow& window;
    };

    std::unique_ptr<te::Plugin::EditorComponent> editor;
    std::unique_ptr<PluginEdits> edits;
    juce::KeyListener* const keys;
    juce::String track;                                 // whose plugin it is
    Limits limits { *this };
    std::unique_ptr<juce::ResizableCornerComponent> corner;
    Button closeButton { "Close window", Icon::cross };

    void refresh() override;
    void fitToEditor();
};
}
