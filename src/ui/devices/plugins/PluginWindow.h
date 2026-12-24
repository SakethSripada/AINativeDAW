#pragma once

#include "ui/controls/Button.h"
#include "ui/devices/plugins/PluginEdits.h"
#include "ui/support/FrameClock.h"
#include <tracktion_engine/tracktion_engine.h>

namespace daw::ui
{
namespace te = tracktion;

/** A third-party plugin's own interface under a header of ours. Tracktion owns the window and
    deletes it before the plugin, whatever the reason that the plugin goes. */
class PluginWindow final : public juce::TopLevelWindow, private FrameClock::Client
{
public:
    static constexpr int headerHeight = 26;

    /** Null if the plugin has no interface of its own. With a session, what is done in the window can be undone. */
    static std::unique_ptr<juce::Component> create (te::Plugin&, commands::Session* = nullptr, juce::KeyListener* = nullptr);

    ~PluginWindow() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void moved() override;
    void childBoundsChanged (juce::Component*) override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    PluginWindow (te::Plugin&, std::unique_ptr<te::Plugin::EditorComponent>, commands::Session*, juce::KeyListener*);

    /** Lets the plugin say which sizes it takes, while the edge is dragged. */
    struct Limits final : juce::ComponentBoundsConstrainer
    {
        explicit Limits (PluginWindow& w) : window (w) {}
        void checkBounds (juce::Rectangle<int>&, const juce::Rectangle<int>&, const juce::Rectangle<int>&, bool, bool, bool, bool) override;
        PluginWindow& window;
    };

    te::Plugin& plugin;
    std::unique_ptr<te::Plugin::EditorComponent> editor;
    std::unique_ptr<PluginEdits> edits;
    juce::KeyListener* const keys;
    Limits limits { *this };
    std::unique_ptr<juce::ResizableCornerComponent> corner;
    Button closeButton { "Close window", Icon::cross };
    juce::ComponentDragger dragger;
    FrameClock::Window window { *this };
    bool isPlaced = false;
    double lastLook = 0.0;

    void fitToEditor();
    void close();
    void frame (double seconds) override;
};
}
